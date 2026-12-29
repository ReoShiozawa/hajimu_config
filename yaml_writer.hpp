#pragma once
#include <yaml.h>

class YamlWriter {
    yaml_emitter_t emitter{};
    yaml_event_t event{};
    string out;
    size_t count=0;
    static int append(void* ctx,unsigned char* bytes,size_t len){
        auto& s=static_cast<YamlWriter*>(ctx)->out;
        if(s.size()+len>8*1024*1024) return 0;
        try{ s.append(reinterpret_cast<char*>(bytes),len); }
        catch(...){ return 0; }
        return 1;
    }
    void emit(int ok){
        check(ok && yaml_emitter_emit(&emitter,&event),"YAML出力失敗 (上限8 MiB)");
    }
    void scalarValue(const string& text,bool quoted){
        check(text.size()<=8*1024*1024,"8 MiB超過");
        emit(yaml_scalar_event_initialize(&event,nullptr,nullptr,
            reinterpret_cast<const yaml_char_t*>(text.c_str()),int(text.size()),1,1,
            quoted?YAML_DOUBLE_QUOTED_SCALAR_STYLE:YAML_PLAIN_SCALAR_STYLE));
    }
    void node(const Json& j){
        check(++count<=100000,"YAMLの値が多すぎます");
        if(j.is_object()){
            emit(yaml_mapping_start_event_initialize(&event,nullptr,nullptr,1,YAML_BLOCK_MAPPING_STYLE));
            for(auto& [k,v]:j.items()){
                scalarValue(k,true);
                node(v);
            }
            emit(yaml_mapping_end_event_initialize(&event));
        }else if(j.is_array()){
            emit(yaml_sequence_start_event_initialize(&event,nullptr,nullptr,1,YAML_BLOCK_SEQUENCE_STYLE));
            for(auto& v:j) node(v);
            emit(yaml_sequence_end_event_initialize(&event));
        }else if(j.is_string()) scalarValue(j.get_ref<const string&>(),true);
        else scalarValue(j.dump(),false);
    }
public:
    YamlWriter(){
        check(yaml_emitter_initialize(&emitter),"YAML初期化失敗");
        yaml_emitter_set_output(&emitter,append,this);
        yaml_emitter_set_unicode(&emitter,1);
        yaml_emitter_set_width(&emitter,-1);
    }
    ~YamlWriter(){yaml_emitter_delete(&emitter);}
    string write(const Json& j,bool all){
        emit(yaml_stream_start_event_initialize(&event,YAML_UTF8_ENCODING));
        auto document=[&](const Json& doc){
            emit(yaml_document_start_event_initialize(&event,nullptr,nullptr,nullptr,!all));
            node(doc);
            emit(yaml_document_end_event_initialize(&event,1));
        };
        if(all){
            for(auto& doc:j) document(doc);
        }else document(j);
        emit(yaml_stream_end_event_initialize(&event));
        return std::move(out);
    }
};
