#include "network_service.h"

#include "drivers/mac/stm32f4xx_eth_driver.h"
#include "drivers/phy/lan8742_driver.h"
#include "http_service.h"

#define APP_IP_ADDRESS  "192.168.0.239"
#define APP_SUBNET_MASK "255.255.255.0"
#define APP_GATEWAY     "0.0.0.0"
#define APP_MAC_ADDRESS "02-AB-CD-EF-04-01"

static NetInterface *appInterface;

error_t NetworkService_Start(void)
{
  Ipv4Addr address;
  MacAddr mac;
  error_t error = netInit();
  if(error) return error;

  appInterface = &netInterface[0];
  netSetInterfaceName(appInterface, "eth0");
  netSetHostname(appInterface, "iot-gateway");
  macStringToAddr(APP_MAC_ADDRESS, &mac);
  netSetMacAddr(appInterface, &mac);
  netSetDriver(appInterface, &stm32f4xxEthDriver);
  netSetPhyDriver(appInterface, &lan8742PhyDriver);
  error = netConfigInterface(appInterface);
  if(error) return error;

  ipv4StringToAddr(APP_IP_ADDRESS, &address);
  ipv4SetHostAddr(appInterface, address);
  ipv4StringToAddr(APP_SUBNET_MASK, &address);
  ipv4SetSubnetMask(appInterface, address);
  ipv4StringToAddr(APP_GATEWAY, &address);
  ipv4SetDefaultGateway(appInterface, address);

  return HttpService_Start(appInterface);
}

NetInterface *NetworkService_GetInterface(void)
{
  return appInterface;
}
