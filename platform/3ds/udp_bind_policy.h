#ifndef TEEWORLDS_3DS_UDP_BIND_POLICY_H
#define TEEWORLDS_3DS_UDP_BIND_POLICY_H

/* SOC on hardware can reject bind(INADDR_ANY, 0) with EINVAL. Select an
 * explicit ephemeral port for every unspecified UDP bind, including the
 * contact/server-browser socket. Keep explicitly configured ports unchanged.
 * This header is also used by the native startup regression test. */
static inline int tw_3ds_udp_random_port(unsigned port, int requested_random)
{
	return requested_random || port == 0;
}

#endif
