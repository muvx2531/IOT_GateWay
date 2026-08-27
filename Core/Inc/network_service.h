#ifndef NETWORK_SERVICE_H
#define NETWORK_SERVICE_H

#include "core/net.h"

error_t NetworkService_Start(void);
NetInterface *NetworkService_GetInterface(void);

#endif
