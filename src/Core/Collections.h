#pragma once
#include "Script.h"
#include <string_view>

namespace pie::detail {
struct CollectionType {
    bool list=false;
    std::string key,value;
    bool array=false;
    explicit operator bool() const {return !key.empty();}
    std::string item() const {return value+(array?"()":"");}
};
CollectionType collectionType(std::string_view type);
void checkCollectionType(const CollectionType&,const Program&,Location);
struct CollectionMember {
    std::string owner,method;
    CollectionType type;
};
CollectionMember collectionMember(const Program&,const Routine*,const std::string& name);
using CollectionItem=std::variant<Value,ArrayValue>;
using CollectionKey=std::variant<int64_t,StringValue>;
class CollectionState {
    struct Less {
        const Program* program;
        bool textual;
        bool operator()(const CollectionKey&,const CollectionKey&)const;
    };
    std::vector<CollectionItem> list_;
    std::map<CollectionKey,CollectionItem,Less> map_;
    size_t used_=0;
    size_t cost(const CollectionItem&)const;
    void room(size_t old,size_t next,bool extra,Location)const;
    size_t index(const CollectionKey&,Location,bool end=false)const;
public:
    const CollectionType type;
    const Program& program;
    CollectionState(CollectionType,const Program&,bool textual);
    bool textual()const{return map_.key_comp().textual;}
    size_t size()const{return type.list?list_.size():map_.size();}
    CollectionKey key(Value,Location)const;
    const CollectionItem* find(const CollectionKey&,Location)const;
    const CollectionItem& get(const CollectionKey&,Location)const;
    void put(const CollectionKey&,CollectionItem,bool add,Location);
    bool erase(const CollectionKey&,Location);
    void clear();
    ArrayValue keys()const;
    ArrayValue values(Location)const;
    std::string encode(Location,const std::function<void()>&)const;
    void decode(std::string_view,Location,const std::function<void()>&);
};
}
