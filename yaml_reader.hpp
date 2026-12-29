#pragma once
#include <yaml.h>

// Consume events directly: aliases never expand and duplicate keys remain visible.
class YamlReader {
    yaml_parser_t parser{};
    yaml_event_t event{};
    size_t count=0;
    void next(){
        yaml_event_delete(&event);
        if(!yaml_parser_parse(&parser,&event))
            throw runtime_error("YAML構文エラー 行"+to_string(parser.problem_mark.line+1));
    }
    string token(){
        auto& s=event.data.scalar;
        check(event.type==YAML_SCALAR_EVENT && !s.anchor && !s.tag,"YAMLのキー・タグが未対応です");
        return string(reinterpret_cast<char*>(s.value),s.length);
    }
    Json node(int depth){
        check(++count<=100000,"YAMLの値が多すぎます");
        check(depth<=64,"YAMLの入れ子が深すぎます");
        if(event.type==YAML_MAPPING_START_EVENT){
            auto& m=event.data.mapping_start;
            check(!m.anchor && !m.tag,"アンカー・タグは使えません");
            Json obj=Json::object();
            next();
            while(event.type!=YAML_MAPPING_END_EVENT){
                string k=token();
                check(!obj.contains(k),"YAMLキー重複");
                next();
                obj[k]=node(depth+1);
                next();
            }
            return obj;
        }
        if(event.type==YAML_SEQUENCE_START_EVENT){
            auto& s=event.data.sequence_start;
            check(!s.anchor && !s.tag,"アンカー・タグは使えません");
            Json arr=Json::array();
            next();
            while(event.type!=YAML_SEQUENCE_END_EVENT){
                arr.push_back(node(depth+1));
                next();
            }
            return arr;
        }
        string t=token();
        if(event.data.scalar.style==YAML_PLAIN_SCALAR_STYLE){
            if(t.empty() || t=="~" || t=="null" || t=="Null" || t=="NULL") return nullptr;
            if(t=="true" || t=="True" || t=="TRUE") return true;
            if(t=="false" || t=="False" || t=="FALSE") return false;
            if(t.find_first_not_of("-+0123456789.eE")==string::npos){
                try{
                    auto number=Json::parse(t);
                    // JSON parsers may silently promote overflowing integers to double.
                    check(!number.is_number_float() || t.find_first_of(".eE")!=string::npos,
                          "YAML整数の範囲外です");
                    return number;
                }catch(const Json::parse_error&){
                    return t; // e.g. an identifier with leading zeros
                }catch(const Json::out_of_range&){
                    throw runtime_error("YAML数値の範囲外です");
                }
            }
        }
        return t;
    }
public:
    explicit YamlReader(const string& s){
        check(yaml_parser_initialize(&parser),"YAML初期化失敗");
        yaml_parser_set_input_string(&parser,reinterpret_cast<const unsigned char*>(s.data()),s.size());
    }
    ~YamlReader(){yaml_event_delete(&event); yaml_parser_delete(&parser);}
    Json parse(bool all){
        next();
        next();
        Json docs=Json::array();
        while(event.type!=YAML_STREAM_END_EVENT){
            check(all || docs.empty(),"複数文書には yaml-all を指定してください");
            check(event.type==YAML_DOCUMENT_START_EVENT,"YAML文書が必要です");
            next();
            docs.push_back(node(all?1:0));
            next();
            check(event.type==YAML_DOCUMENT_END_EVENT,"YAML文書末尾が不正です");
            next();
        }
        if(all) return docs;
        if(docs.empty()) return Json::object();
        return std::move(docs.front());
    }
};
