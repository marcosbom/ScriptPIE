#pragma once

#include <cstdint>
#include <new>
#include <string>

#ifdef _WIN32
#define PIE_SPX_EXPORT extern "C" __declspec(dllexport)
#else
#define PIE_SPX_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace pie::spx {
struct Failure { int32_t code; std::string message; };
inline thread_local int32_t errorCode=0;
inline thread_local std::string errorMessage;

inline int32_t lastError(const char** message) noexcept {
    if(message)*message=errorMessage.c_str();
    return errorCode;
}
template<typename Result,typename Call>
Result call(const Call& operation) noexcept {
    errorCode=0;
    errorMessage.clear();
    try{return operation();}
    catch(Failure& error){errorCode=error.code;errorMessage.swap(error.message);}
    catch(const std::bad_alloc&){errorCode=1003;}
    catch(...){errorCode=1004;}
    return Result{};
}
}
