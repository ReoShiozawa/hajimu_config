#pragma once
#include "bridge.hpp"
#include <set>

namespace schema {
enum class Kind {Text,Number,Integer,Bool,Array,Dict};
inline Kind kind(const string& name){
    if(name=="string" || name=="文字列") return Kind::Text;
    if(name=="number" || name=="数値") return Kind::Number;
    if(name=="integer" || name=="整数") return Kind::Integer;
    if(name=="bool" || name=="真偽値") return Kind::Bool;
    if(name=="array" || name=="配列") return Kind::Array;
    if(name=="dict" || name=="辞書") return Kind::Dict;
    throw runtime_error("未対応の型名です");
}
inline bool matches(const Json& value,Kind type){
    switch(type){
    case Kind::Text: return value.is_string();
    case Kind::Number: return value.is_number();
    case Kind::Integer: return value.is_number_integer();
    case Kind::Bool: return value.is_boolean();
    case Kind::Array: return value.is_array();
    case Kind::Dict: return value.is_object();
    }
    return false;
}
inline void checkPath(const Json& path,bool edit){
    check(path.is_array() && path.size()<=64 && (!edit || !path.empty()),"パスの長さが不正です");
    for(auto& step:path)
        check(step.is_string() || (step.is_number_integer() && step>=0 && step<=INT32_MAX),
              "パスにはキーまたは非負の整数が必要です");
}
// 欠落と親の型違いを分け、任意項目でも不正な構造は見逃さない。
inline Json* locate(Json& data,const Json& path,size_t depth,bool& wrong){
    Json* node=&data;
    for(size_t i=0;i<depth;i++){
        auto& step=path[i];
        if(step.is_string()){
            if(!node->is_object()){wrong=true;return nullptr;}
            auto it=node->find(step.get_ref<const string&>());
            if(it==node->end()) return nullptr;
            node=&*it;
        }else{
            if(!node->is_array()){wrong=true;return nullptr;}
            auto index=step.get<size_t>();
            if(index>=node->size()) return nullptr;
            node=&(*node)[index];
        }
    }
    return node;
}
inline void edit(Json& data,const Value& steps,const Value* value){
    auto path=convert(steps);
    checkPath(path,true);
    bool wrong=false;
    Json* parent=locate(data,path,path.size()-1,wrong);
    check(parent,"変更先の親が存在しないか構造が不正です");
    auto& leaf=path.back();
    if(leaf.is_string()){
        check(parent->is_object(),"変更先には辞書が必要です");
        auto& key=leaf.get_ref<const string&>();
        if(value) (*parent)[key]=convert(*value,int(path.size()));
        else check(parent->erase(key)==1,"削除するキーがありません");
    }else{
        check(parent->is_array(),"変更先には配列が必要です");
        auto index=leaf.get<size_t>();
        check(index<parent->size() || (value && index==parent->size()),"配列の範囲外です");
        if(value) (*parent)[index]=convert(*value,int(path.size()));
        else parent->erase(index);
    }
}

inline Kind readType(const Json& name){
    check(name.is_string(),"型名は文字列で指定してください");
    return kind(name.get_ref<const string&>());
}
inline Kind checkRule(const Json& rule){
    static const set<string> allowed={"path","type","required","min","max","min_length","max_length","enum","items"};
    check(rule.is_object() && rule.contains("type") && rule.contains("path"),"path と type が必要です");
    for(auto& entry:rule.items()) check(allowed.count(entry.key()),"未対応の制約です");
    checkPath(rule["path"],false);
    Kind type=readType(rule["type"]);
    if(rule.contains("required")) check(rule["required"].is_boolean(),"required には真偽値が必要です");
    for(auto key:{"min","max"}) if(rule.contains(key))
        check((type==Kind::Integer || type==Kind::Number) && rule[key].is_number(),"数値の制約が不正です");
    for(auto key:{"min_length","max_length"}) if(rule.contains(key))
        check((type==Kind::Text || type==Kind::Dict || type==Kind::Array) &&
              rule[key].is_number_integer() && rule[key]>=0,"長さの制約が不正です");
    if(rule.contains("min") && rule.contains("max"))
        check(rule["min"]<=rule["max"],"数値の範囲が逆です");
    if(rule.contains("min_length") && rule.contains("max_length"))
        check(rule["min_length"]<=rule["max_length"],"長さの範囲が逆です");
    if(rule.contains("enum")){
        auto& values=rule["enum"];
        check(type!=Kind::Array && type!=Kind::Dict && values.is_array() &&
              !values.empty() && values.size()<=256,"列挙の指定が不正です");
        for(auto& option:values) check(matches(option,type),"列挙値の型が違います");
    }
    if(rule.contains("items")){
        check(type==Kind::Array,"items は配列専用です");
        readType(rule["items"]);
    }
    return type;
}

inline Json errors(Json& data,const Value& rules){
    int count=len(rules);
    check(count>=1 && count<=1024,"制約規則は1～1024件必要です");
    Json issues=Json::array();
    for(int i=0;i<count;i++){
        Json rule;
        Kind type;
        try{
            rule=convert(at(rules,i));
            type=checkRule(rule);
        }catch(const runtime_error& e){
            throw runtime_error("制約規則"+to_string(i+1)+": "+e.what());
        }
        // 報告には規則番号と理由だけを含め、キーや設定値を複製しない。
        auto report=[&](const char* code,const char* message){
            issues.push_back({{"rule",i+1},{"code",code},{"message",message}});
        };
        bool wrong=false;
        auto& path=rule["path"];
        auto value=locate(data,path,path.size(),wrong);
        if(!value){
            if(wrong) report("structure","親の型が違います");
            else if(rule.value("required",true)) report("required","必須項目がありません");
            continue;
        }
        if(!matches(*value,type)){report("type","型が違います");continue;}
        if(rule.contains("min") && *value<rule["min"]) report("min","下限未満です");
        if(rule.contains("max") && *value>rule["max"]) report("max","上限を超えています");
        if(rule.contains("min_length") || rule.contains("max_length")){
            size_t size=value->size();
            if(value->is_string()){
                auto& s=value->get_ref<const string&>();
                size=count_if(s.begin(),s.end(),[](unsigned char c){return (c&192)!=128;});
            }
            if(rule.contains("min_length") && size<rule["min_length"]) report("min_length","長さが不足しています");
            if(rule.contains("max_length") && size>rule["max_length"]) report("max_length","長さの上限を超えています");
        }
        if(rule.contains("enum")){
            auto& values=rule["enum"];
            if(find(values.begin(),values.end(),*value)==values.end()) report("enum","候補にありません");
        }
        if(rule.contains("items")){
            auto itemType=readType(rule["items"]);
            for(size_t j=0;j<value->size();j++){
                if(matches((*value)[j],itemType)) continue;
                report("items","配列要素の型が違います");
                issues.back()["index"]=j;
                break;
            }
        }
    }
    return issues;
}
}
