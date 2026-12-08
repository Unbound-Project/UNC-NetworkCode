#include "endpoint.h"
#include "net_direct_index.h"
#include <cassert>

int main()
{
    Endpoint endpoint{};
    assert(endpoint_parse("127.0.0.1:20800", &endpoint));
    assert(endpoint.port == NETDIRECT_INDEX_DEFAULT_PORT);
    unsigned int ip = 0, local = 0;
    unsigned short port = 0;
    NetDirectIndex_SetAddress("");
    assert(!NetDirectIndex_GetAddress(&ip, &port, &local));
}
