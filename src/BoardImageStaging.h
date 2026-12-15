#pragma once
#include "BoardPartitionPolicy.h"

namespace uspmini {
enum class StageState : uint8_t { Idle, Prefix, Writing, Verified, Failed };

// Backend contract: begin(policy,size), write(data,n), finish(), abort(),
// verifyReadback(size,digest). finish() consumes its handle even on error.
// No activation API is exposed. Expected digest must come from a separately
// authenticated admission mechanism, not solely from the uploading client.
template<class Backend>
class BoardImageStaging {
 public:
  explicit BoardImageStaging(Backend& backend):backend_(backend){}
  BoardImageStaging(const BoardImageStaging&)=delete;
  BoardImageStaging& operator=(const BoardImageStaging&)=delete;
  ~BoardImageStaging(){cancel();}

  bool start(const AppBoardPolicy& policy,size_t bytes,const uint8_t* digest) {
    if(state_!=StageState::Idle) return fail();
    if(!digest || !validBoardPolicy(policy) || bytes<kAppPrefixBytes+32 || policy.slot<8192 ||
       bytes>policy.slot-8192) return fail();
    policy_=policy; expected_=bytes;
    memcpy(digest_,digest,sizeof(digest_));
    state_=StageState::Prefix;
    return true;
  }

  bool feed(const uint8_t* p,size_t n) {
    if(state_!=StageState::Prefix && state_!=StageState::Writing) return fail();
    if((!p && n) || n>expected_-received_) return fail();
    received_+=n;
    if(state_==StageState::Prefix){
      const size_t room=sizeof(prefix_)-prefixSize_;
      const size_t take=n<room?n:room;
      if(take){memcpy(prefix_+prefixSize_,p,take);p+=take;n-=take;}
      prefixSize_+=take;
      if(prefixSize_!=sizeof(prefix_)) return true;
      if(appPreflight(prefix_,sizeof(prefix_),policy_)!=ImagePreflight::Ok)
        return fail();
      if(!backend_.begin(policy_,expected_)) return fail();
      state_=StageState::Writing;
      if(!backend_.write(prefix_,sizeof(prefix_))) return fail();
    }
    if(n && !backend_.write(p,n)) return fail();
    return true;
  }

  // Only called once the whole request (not just one multipart file) is
  // accepted. A second file, missing bytes or transport abort must cancel.
  bool finish() {
    if(state_!=StageState::Writing || received_!=expected_) return fail();
    state_=StageState::Failed; // finish consumes handle even on failure
    if(!backend_.finish()) return false;
    if(!backend_.verifyReadback(expected_,digest_)) return false;
    state_=StageState::Verified;
    return true;
  }
  void cancel(){if(state_!=StageState::Idle) fail();}
  StageState state() const{return state_;}

 private:
  bool fail(){
    if(state_==StageState::Writing) backend_.abort();
    state_=StageState::Failed;
    return false;
  }
  Backend& backend_;
  AppBoardPolicy policy_{};
  StageState state_=StageState::Idle;
  size_t expected_=0,received_=0,prefixSize_=0;
  uint8_t prefix_[kAppPrefixBytes]{},digest_[32]{};
};
} // namespace uspmini
