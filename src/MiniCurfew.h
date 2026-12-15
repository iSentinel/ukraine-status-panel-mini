// MiniCurfew.h - the curfew hours the owner typed in.
//
// The hours differ between regions and change, and there is no source to
// read them from, so the owner sets them by hand in the web page. While
// the curfew is on, the quiet footer says until when.
#pragma once
namespace uspmini {
/**
 * Minute of the day when the curfew ends, or -1 when it is not on now.
 *
 * @param on    the owner switched the curfew note on.
 * @param start first minute of the curfew, 0..1439 from local midnight.
 * @param end   first minute after the curfew; smaller than `start` when
 *              the curfew runs over midnight (23:00 to 05:00).
 * @param now   current minute of the day, or -1 while the time is unknown.
 */
inline int curfewEnd(bool on,int start,int end,int now) {
  if(!on||start==end||now<0)return -1;
  const bool inside=start<end?(now>=start&&now<end):(now>=start||now<end);
  return inside?end:-1;
}
}
