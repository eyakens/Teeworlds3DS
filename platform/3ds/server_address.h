#ifndef TEEWORLDS_3DS_SERVER_ADDRESS_H
#define TEEWORLDS_3DS_SERVER_ADDRESS_H

/* Console-safe IPv4/ASCII hostname syntax, with an optional UDP port.
 * DNS resolution and actual IPv4 validity remain the networking layer's job. */
static inline int tw_3ds_valid_server_address(const char *address)
{
	if(!address || !*address) return 0;
	unsigned length=0,host_length=0,port=0,port_digits=0;
	int in_port=0;
	for(const unsigned char *p=(const unsigned char *)address;*p;p++)
	{
		if(++length>255) return 0;
		if(*p==':')
		{
			if(in_port || !host_length) return 0;
			in_port=1;continue;
		}
		if(in_port)
		{
			if(*p<'0' || *p>'9' || ++port_digits>5) return 0;
			port=port*10+*p-'0';if(port>65535) return 0;
		}
		else
		{
			if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='-')) return 0;
			host_length++;
		}
	}
	return host_length>0 && (!in_port || (port_digits>0 && port>0));
}

#endif
