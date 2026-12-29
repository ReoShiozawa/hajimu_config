#pragma once

static string trim(const string& s){
    auto a=s.find_first_not_of(" \t\r");
    return a==string::npos?"":s.substr(a,s.find_last_not_of(" \t\r")-a+1);
}
static void validKey(const string& k,bool env){
    check(!k.empty() && trim(k)==k && k.find_first_of("=;#[]\r\n")==string::npos,
          "キーが不正です");
    if(env){
        constexpr auto names="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_";
        check(k.find_first_of(names)==0 &&
              k.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789")==string::npos,
              "環境変数名が不正です");
    }
}
static bool comment(char c,bool env){return c=='#' || (!env && c==';');}
static string readValue(const string& s,bool env){
    if(s.empty()) return "";
    if(s[0]=='"' || s[0]=='\''){
        for(size_t i=1;i<s.size();++i){
            if(s[0]=='"' && s[i]=='\\'){ ++i; continue; }
            if(s[i]!=s[0]) continue;
            string tail=trim(s.substr(i+1));
            check(tail.empty() || comment(tail[0],env),"引用符の後が不正です");
            if(s[0]=='\'') return s.substr(1,i-1);
            return Json::parse(s.substr(0,i+1)).get<string>();
        }
        throw runtime_error("閉じ引用符がありません");
    }
    for(size_t i=0;i<s.size();++i)
        if(comment(s[i],env) && (!i || s[i-1]==' ' || s[i-1]=='\t')) return trim(s.substr(0,i));
    return s;
}
static Json readLines(const string& input,bool env){
    Json root=Json::object();
    Json* section=&root;
    istringstream in(input);
    string line;
    int n=0;
    while(getline(in,line)){
        ++n;
        line=trim(line);
        if(line.empty() || comment(line[0],env)) continue;
        try{
            if(!env && line[0]=='['){
                size_t end=line.find(']');
                check(end!=string::npos,"セクションが不正です");
                string tail=trim(line.substr(end+1));
                check(tail.empty() || comment(tail[0],false),"見出しが不正です");
                string name=trim(line.substr(1,end-1));
                validKey(name,false);
                check(!root.contains(name),"セクション重複");
                root[name]=Json::object();
                section=&root[name];
                continue;
            }
            if(env && (line.rfind("export ",0)==0 || line.rfind("export\t",0)==0))
                line=trim(line.substr(7));
            auto pos=line.find('=');
            check(pos!=string::npos,"= が必要です");
            string k=trim(line.substr(0,pos));
            validKey(k,env);
            check(!section->contains(k),"キー重複");
            (*section)[k]=readValue(trim(line.substr(pos+1)),env);
        }catch(const exception&){
            throw runtime_error("設定行が不正または重複: 行"+to_string(n));
        }
    }
    return root;
}
static string writeLines(const Json& root,bool env){
    string out;
    auto entry=[&](const string& k,const Json& v){
        validKey(k,env);
        check(v.is_primitive() && !v.is_null(),"値は文字列・数値・真偽値に限ります");
        out+=k+"="+v.dump()+"\n";
    };
    for(auto& [k,v]:root.items()) if(env || !v.is_object()) entry(k,v);
    if(!env) for(auto& [name,values]:root.items()) if(values.is_object()){
        validKey(name,false);
        out+="["+name+"]\n";
        for(auto& [k,v]:values.items()) entry(k,v);
    }
    return out;
}
