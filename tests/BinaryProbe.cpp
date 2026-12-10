#include <cstdint>
#include <cstddef>
#ifdef _WIN32
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C"
#endif
#pragma pack(push,1)
struct Packet {uint8_t tag;int16_t code;int32_t count;int64_t stamp;float real;double exact;uint8_t valid;};
#pragma pack(pop)
static_assert(sizeof(Packet)==28&&offsetof(Packet,count)==3&&offsetof(Packet,exact)==19,"packed C ABI");
API uint32_t binary_probe_version(){return 1;}
API uint64_t binary_probe_size(){return sizeof(Packet);}
API int32_t binary_probe_packet(void* data,uint64_t count,uint64_t stride){
    if(!data||!count||stride!=sizeof(Packet))return -1;
    auto p=static_cast<Packet*>(data);
    if(p[0].tag!=171||p[0].code!=-2||p[0].count!=305419896||p[0].stamp!=72623859790382856LL||p[0].real!=1.5f||p[0].exact!=-2.25||p[0].valid!=1)return -2;
    p[0].count=123456789;p[0].code=-1234;
    if(count>1){p[1].tag=77;p[1].exact=9.5;}
    return 0;
}
API int32_t binary_probe_integer(void* data,uint64_t count,uint64_t stride){
    if(!data||count!=3||stride!=sizeof(int32_t))return -1;
    auto values=static_cast<int32_t*>(data);if(values[0]!=-2147483647-1||values[1]!=17||values[2]!=2147483647)return -2;
    values[0]=42;values[1]=-99;values[2]=7;return 0;
}
