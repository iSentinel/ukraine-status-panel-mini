#pragma once
// Polling adapter for WiFiClient available/read/connected semantics.
template<class Client,class Idle>
class ShellyPollSource {
 public:
  ShellyPollSource(Client& client,Idle& idle):client_(client),idle_(idle){}
  int next() {
    if(client_.available()>0)return client_.read();
    return client_.connected()?-2:-1;
  }
  void idle(){idle_();}
 private:
  Client& client_;
  Idle& idle_;
};
