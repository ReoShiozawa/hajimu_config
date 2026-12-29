#include <fcntl.h>
#include <sys/stat.h>
#include "bridge.hpp"
#include "output.hpp"
#include "toml.hpp"
#include "yaml_reader.hpp"
#include "yaml_writer.hpp"
#include "lines.hpp"

namespace {
constexpr size_t maxSize=8*1024*1024;
void validate(const Json& j){
    if(j.is_string()) check(j.get_ref<const string&>().find('\0')==string::npos,"NULは未対応です");
    if(j.is_number()){
        double x=j.get<double>();
        check(isfinite(x) && (!j.is_number_integer() || abs(x)<=9007199254740991.),"数値の範囲外です");
    }
    if(j.is_structured()) for(auto& [k,v]:j.items()){
        check(k.find('\0')==string::npos,"キーにNULは使えません");
        validate(v);
    }
}

// v1.6.0 owns returned dictionaries and lazily builds their hash index.
Value result(const Json& j){
    if(j.is_null()) return hajimu_null();
    if(j.is_boolean()) return hajimu_bool(j.get<bool>());
    if(j.is_number()) return hajimu_number(j.get<double>());
    if(j.is_string()) return textValue(j.get_ref<const string&>());
    if(j.is_array()){
        Value v=hajimu_array();
        for(auto& x:j) hajimu_array_push(&v,result(x));
        return v;
    }
    Value v{};
    v.type=VALUE_DICT;
    auto& d=v.dict;
    d.capacity=max(4,int(j.size()));
#if defined(_WIN32) && !defined(HAJIMU_HOST_UCRT)
    d.keys=static_cast<char**>(hostAllocate(size_t(d.capacity)*sizeof(char*)));
    d.values=static_cast<Value*>(hostAllocate(size_t(d.capacity)*sizeof(Value)));
#else
    d.keys=static_cast<char**>(calloc(d.capacity,sizeof(char*)));
    d.values=static_cast<Value*>(calloc(d.capacity,sizeof(Value)));
#endif
    check(d.keys && d.values,"メモリ不足");
    for(auto& [k,x]:j.items()){
        d.keys[d.length]=textValue(k).string.data;
        check(d.keys[d.length],"メモリ不足");
        d.values[d.length++]=result(x);
    }
    return v;
}

Json fromToml(const toml::node& node,bool typed,int depth=0){
    check(depth<=64,"TOMLの入れ子が深すぎます");
    if(auto t=node.as_table()){
        Json j=Json::object();
        for(auto& [k,v]:*t){
            check(!typed || k.str()!="$toml","toml-typed では $toml は予約キーです");
            j[string(k.str())]=fromToml(v,typed,depth+1);
        }
        return j;
    }
    if(auto a=node.as_array()){
        Json j=Json::array();
        for(auto& x:*a) j.push_back(fromToml(x,typed,depth+1));
        return j;
    }
    if(auto v=node.as_integer()) return v->get();
    if(auto v=node.as_floating_point()) return v->get();
    if(auto v=node.as_boolean()) return v->get();
    if(auto v=node.as_string()) return v->get();
    ostringstream out;
    if(auto v=node.as_date()) out<<v->get();
    else if(auto v=node.as_time()) out<<v->get();
    else out<<node.as_date_time()->get();
    if(!typed) return out.str();
    check(depth<64,"日時を含む入れ子が深すぎます");
    string kind=node.is_date()?"date":node.is_time()?"time":
        node.as_date_time()->get().offset?"offset_datetime":"local_datetime";
    return Json{{"$toml",kind},{"value",out.str()}};
}

// Accept only a single temporal literal, never a fragment of a TOML document.
toml::table temporal(const Json& j){
    check(j.size()==2 && j.contains("value") && j.at("value").is_string(),"日時辞書が不正です");
    auto& s=j.at("value").get_ref<const string&>();
    check(!s.empty() && s.size()<=35 && s.find_first_not_of("0123456789-+:TtZz. ")==string::npos,
          "日時書式が不正です");
    try{
        auto t=toml::parse("x="+s);
        check(t.size()==1 && t.get("x"),"日時が必要です");
        auto& x=*t.get("x");
        check((x.is_date() || x.is_time() || x.is_date_time()) &&
              fromToml(x,true).at("$toml")==j.at("$toml"),"日時型が一致しません");
        return t;
    }catch(const toml::parse_error&){
        throw runtime_error("TOML日時が不正です");
    }
}

template<class Container>
void fillToml(Container& c,const Json& j,bool typed){
    for(auto& [k,v]:j.items()){
        auto add=[&,key=k](auto&& x){
            if constexpr(is_same_v<Container,toml::table>) c.insert(key,std::forward<decltype(x)>(x));
            else c.push_back(std::forward<decltype(x)>(x));
        };
        if(typed && v.contains("$toml")){
            auto t=temporal(v);
            add(*t.get("x"));
        }else if(v.is_object()){
            toml::table t;
            fillToml(t,v,typed);
            add(std::move(t));
        }else if(v.is_array()){
            toml::array a;
            fillToml(a,v,typed);
            add(std::move(a));
        }else if(v.is_string()) add(v.get<string>());
        else if(v.is_boolean()) add(v.get<bool>());
        else if(v.is_number_integer()) add(v.get<int64_t>());
        else if(v.is_number_float()) add(v.get<double>());
        else throw runtime_error("TOMLにnullはありません");
    }
}

string formatName(string s){
    if(!s.empty() && s.front()=='.') s.erase(0,1);
    for(char& c:s) if(c>='A' && c<='Z') c+=32;
    if(s=="yml") s="yaml";
    if(s=="dotenv") s="env";
    check(s=="toml" || s=="toml-typed" || s=="yaml" || s=="yaml-all" ||
          s=="ini" || s=="env","形式を確認してください");
    return s;
}
string infer(const string& path){
    auto p=fs::u8path(path);
    auto name=p.filename().u8string();
    if(name==".env" || name.rfind(".env.",0)==0) return "env";
    return formatName(p.extension().u8string());
}
Value decode(const string& fmt,string s){
    check(s.size()<=maxSize && s.find('\0')==string::npos,"8 MiB超過またはNUL");
    if(s.rfind("\xef\xbb\xbf",0)==0) s.erase(0,3);
    Json j;
    if(fmt=="toml" || fmt=="toml-typed"){
        try{j=fromToml(toml::parse(s),fmt=="toml-typed");}
        catch(const toml::parse_error& e){
            throw runtime_error("TOML構文エラー 行"+to_string(e.source().begin.line));
        }
    }else if(fmt=="yaml" || fmt=="yaml-all") j=YamlReader(s).parse(fmt=="yaml-all");
    else j=readLines(s,fmt=="env");
    check(j.is_structured(),"最上位は辞書または配列が必要です");
    validate(j);
    (void)j.dump();
    return result(j);
}
string encode(const string& fmt,const Value& v){
    Json j=convert(v);
    if(fmt=="yaml-all") check(j.is_array(),"文書配列が必要です");
    else check(j.is_object() || (fmt=="yaml" && j.is_array()),"辞書が必要です");
    string out;
    if(fmt=="toml" || fmt=="toml-typed"){
        check(fmt!="toml-typed" || !j.contains("$toml"),"最上位に $toml は使えません");
        (void)j.dump();
        toml::table t;
        fillToml(t,j,fmt=="toml-typed");
        ostringstream stream;
        stream<<t<<'\n';
        out=stream.str();
    }else if(fmt=="yaml" || fmt=="yaml-all") out=YamlWriter().write(j,fmt=="yaml-all");
    else out=writeLines(j,fmt=="env");
    check(out.size()<=maxSize,"8 MiB超過");
    return out;
}
Value parseText(int,Args a){return decode(formatName(str(a[0])),str(a[1]));}
Value dumpText(int,Args a){return textValue(encode(formatName(str(a[0])),a[1]));}
Value loadFile(int n,Args a){
    string path=str(a[0]);
    string fmt=n==1?infer(path):formatName(str(a[1]));
    // Validate the actual descriptor as well as the path before reading.
    check(fs::is_regular_file(fs::u8path(path)),"通常ファイルが必要です");
#ifdef _WIN32
    int fd=_wopen(fs::u8path(path).c_str(),_O_RDONLY|_O_BINARY|_O_NOINHERIT);
#else
    int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOCTTY);
#endif
    check(fd>=0,"開けません");
    struct Close { int fd; ~Close(){::close(fd);} } guard{fd};
#ifdef _WIN32
    struct _stat64 st{};
    check(!_fstat64(fd,&st) && (st.st_mode&_S_IFMT)==_S_IFREG && st.st_size>=0 &&
          uint64_t(st.st_size)<=maxSize,"通常ファイルが必要です (8 MiB以下)");
#else
    struct stat st{};
    check(!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size>=0 &&
          uint64_t(st.st_size)<=maxSize,"通常ファイルが必要です (8 MiB以下)");
#endif
    string s;
    char buf[16384];
    for(;;){
        auto size=::read(fd,buf,sizeof(buf));
        if(size<0 && errno==EINTR) continue;
        check(size>=0,"読み込み失敗");
        if(size==0) break;
        check(size_t(size)<=maxSize-s.size(),"8 MiB超過");
        s.append(buf,size_t(size));
    }
    return decode(fmt,std::move(s));
}
template<bool replace>
Value saveFile(int n,Args a){
    string path=str(a[0]);
    string fmt=n==2?infer(path):formatName(str(a[1]));
    auto status=fs::symlink_status(fs::u8path(path));
    check(!fs::exists(status) || (replace && fs::is_regular_file(status)),
          replace?"通常ファイル以外は置換できません":"保存先が既に存在します");
    auto data=encode(fmt,a[n-1]);
    Output out(path);
    out.append(data.data(),data.size());
    // Publish without replacement even if another writer created the target.
    return out.finish(replace);
}
}
PLUGIN("hajimu_config",
    API("解析","parse",parseText,2), API("文字列化","stringify",dumpText,2),
    API("読む","load",loadFile,1), API("保存","save",saveFile<true>,2),
    API("形式読込","read",loadFile,2), API("形式保存","write",saveFile<true>,3),
    API("新規保存","save_new",saveFile<false>,2),
    API("形式新規保存","write_new",saveFile<false>,3))
