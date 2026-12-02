#ifndef TEEWORLDS_3DS_DISPLAY_FENCE_H
#define TEEWORLDS_3DS_DISPLAY_FENCE_H

// Call only after the preceding GPU queue (and its swap callback) has finished.
// The next transfer must not write the formerly displayed buffer until GSP
// has latched that preceding swap. CPU draw preparation need not wait for this.
template<class TPending,class TWait>
unsigned NativeWaitForDisplayLatch(TPending Pending,TWait Wait)
{
	unsigned Wakeups=0;
	while(Pending()) { Wait();++Wakeups; }
	return Wakeups;
}
#endif
