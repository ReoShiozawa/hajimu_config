#pragma once
#include "bridge.hpp"
#include <optional>
#include <set>

namespace review {
inline const Json* member(const Json& data,const string& key){
    auto found=data.find(key);
    return found==data.end()?nullptr:&*found;
}
inline const char* typeName(const Json* value){
    if(!value) return "missing";
    if(value->is_object()) return "dict";
    if(value->is_array()) return "array";
    if(value->is_boolean()) return "bool";
    if(value->is_string()) return "string";
    if(value->is_number()) return "number";
    return "null";
}

struct Report {
    Json path=Json::array(),rows=Json::array();
    size_t budget=8*1024*1024;
    void reservePath(){
        check(rows.size()<1024,"差分または競合が1024件を超えました");
        for(auto& step:path){
            if(!step.is_string()) continue;
            size_t size=step.get_ref<const string&>().size();
            check(size<=budget,"差分パスの合計が8 MiBを超えました");
            budget-=size;
        }
    }
    void compare(const Json* before,const Json* after,bool summary){
        if(before && after && before->is_object() && after->is_object()){
            for(auto& [key,value]:before->items()){
                path.push_back(key);
                compare(&value,member(*after,key),summary);
                path.erase(path.end()-1);
            }
            for(auto& [key,value]:after->items()) if(!before->contains(key)){
                path.push_back(key);
                compare(nullptr,&value,summary);
                path.erase(path.end()-1);
            }
            return;
        }
        if(before && after && before->is_array() && after->is_array()){
            size_t common=min(before->size(),after->size());
            for(size_t i=0;i<common;i++){
                path.push_back(i);
                compare(&(*before)[i],&(*after)[i],summary);
                path.erase(path.end()-1);
            }
            // 削除で後続の添字がずれないよう末尾から処理する。
            for(size_t i=before->size();i>common;i--){
                path.push_back(i-1);
                compare(&(*before)[i-1],nullptr,summary);
                path.erase(path.end()-1);
            }
            for(size_t i=common;i<after->size();i++){
                path.push_back(i);
                compare(nullptr,&(*after)[i],summary);
                path.erase(path.end()-1);
            }
            return;
        }
        if(before && after && *before==*after) return;
        reservePath();
        if(summary){
            rows.push_back({{"op",!after?"remove":!before?"add":"replace"},{"path",path},
                            {"before_type",typeName(before)},{"after_type",typeName(after)}});
        }else if(after) rows.push_back(Json::array({"set",path,*after}));
        else rows.push_back(Json::array({"remove",path}));
    }

    // 存在しないキーと明示的な null を区別する。配列の並行編集は自動統合しない。
    optional<Json> merge(const Json* base,const Json* current,const Json* proposed,bool inspect){
        auto same=[](const Json* x,const Json* y){return x && y?*x==*y:x==y;};
        if(same(current,proposed) || same(proposed,base) || same(current,base)){
            auto chosen=same(current,base)?proposed:current;
            if(!chosen || inspect) return nullopt;
            return *chosen;
        }
        if(current && proposed && current->is_object() && proposed->is_object() &&
           (!base || base->is_object())){
            Json merged=Json::object();
            set<string> keys;
            for(auto& item:current->items()) keys.insert(item.key());
            for(auto& item:proposed->items()) keys.insert(item.key());
            for(auto& key:keys){
                path.push_back(key);
                auto child=merge(base?member(*base,key):nullptr,member(*current,key),member(*proposed,key),inspect);
                path.erase(path.end()-1);
                if(child) merged[key]=std::move(*child);
            }
            return merged;
        }
        check(inspect,"設定が競合しています。競合一覧を確認してください");
        reservePath();
        rows.push_back(path);
        return nullopt;
    }
};

inline string fold(string key){
    for(char& c:key) if(c>='A' && c<='Z') c+=32;
    return key;
}
inline void omit(Json& data,const set<string>& keys){
    if(data.is_array()){
        for(auto& item:data) omit(item,keys);
    }else if(data.is_object()){
        for(auto it=data.begin();it!=data.end();){
            if(keys.count(fold(it.key()))) it=data.erase(it);
            else {omit(*it,keys);++it;}
        }
    }
}

// 許可した葉だけを新しい辞書に転記し、後から増えた項目を公開しない。
inline Json select(const Json& data,const Value& paths){
    int count=len(paths);
    check(count>=1 && count<=1024,"出力パスは1～1024件必要です");
    Json output=Json::object();
    for(int i=0;i<count;i++){
        auto& path=at(paths,i);
        int depth=len(path);
        check(depth>=1 && depth<=64,"出力パスは1～64段です");
        const Json* source=&data;
        Json* dest=&output;
        for(int j=0;j<depth;j++){
            auto key=str(at(path,j));
            source=member(*source,key);
            check(source,"出力項目が見つかりません");
            dest=&(*dest)[key];
        }
        check(!source->is_structured(),"出力パスには単一の値を指定してください");
        *dest=*source;
    }
    return output;
}
}
