#pragma once
#include "Script.h"
#include <utility>

namespace pie {
// A lost established transport has no data to transfer. Catch the race between
// the status check and I/O, but keep script argument errors and live-link errors.
template<class Connection,class T,class Operation>
T deviceLinkIo(Connection& connection,T empty,Operation&& operation){
    if(!connection.connected())return empty;
    try{return std::forward<Operation>(operation)();}
    catch(const Error& error){
        if(error.code==ErrorCode::DeviceIo&&!connection.connected())return empty;
        throw;
    }
}
}
