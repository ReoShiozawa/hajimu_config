#include <fcntl.h>
#include <sys/stat.h>
#include "bridge.hpp"
#include "schema.hpp"
#include "review.hpp"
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

// 辞書同士だけを再帰的に統合する。配列や null は削除指示ではなく値として扱う。
void mergeSettings(Json& base,Json& overrides){
    for(auto& [key,value]:overrides.items()){
        auto& old=base[key];
        if(old.is_object() && value.is_object()) mergeSettings(old,value);
        else old=std::move(value);
    }
}
Value overlay(int,Args a){
    check(a[0].type==VALUE_DICT && a[1].type==VALUE_DICT,"上書きには辞書が2つ必要です");
    Json base=convert(a[0]),overrides=convert(a[1]);
    mergeSettings(base,overrides);
    return result(base);
}

void checkRoot(const Value& v){
    check(v.type==VALUE_DICT || v.type==VALUE_ARRAY,"設定には辞書または配列が必要です");
}
// 入力は借用し、返す部分だけを複製する。
const Value* lookup(const Value& data,const Value& path){
    int count=len(path);
    check(count<=64,"パスは64段までです");
    const Value* current=&data;
    // 未定義でも後続のパス要素を検査し、指定ミスを既定値で隠さない。
    for(int i=0;i<count;i++){
        auto& step=at(path,i);
        if(step.type==VALUE_STRING){
            string key=str(step);
            if(!current) continue;
            check(current->type==VALUE_DICT,"パスの途中に辞書が必要です");
            auto& dict=current->dict;
            current=nullptr;
            for(int j=0;j<dict.length;j++){
                if(key==dict.keys[j]){
                    current=&dict.values[j];
                    break;
                }
            }
        }else{
            int index=integer(step);
            if(!current) continue;
            check(current->type==VALUE_ARRAY,"パスの途中に配列が必要です");
            current=index<len(*current)?&at(*current,index):nullptr;
        }
    }
    return current;
}
void checkType(const Value& value,const string& type){
    bool ok=false;
    switch(schema::kind(type)){
    case schema::Kind::Text: ok=value.type==VALUE_STRING;break;
    case schema::Kind::Number: ok=value.type==VALUE_NUMBER && isfinite(value.number);break;
    case schema::Kind::Integer:
        ok=value.type==VALUE_NUMBER && abs(value.number)<=9007199254740991. && trunc(value.number)==value.number;
        break;
    case schema::Kind::Bool: ok=value.type==VALUE_BOOL;break;
    case schema::Kind::Array: ok=value.type==VALUE_ARRAY;break;
    case schema::Kind::Dict: ok=value.type==VALUE_DICT;break;
    }
    check(ok,"設定値の型が一致しません");
}
Value getTyped(int n,Args a){
    checkRoot(a[0]);
    const Value* value=lookup(a[0],a[1]);
    auto type=str(a[2]);
    if(n==4){
        checkType(a[3],type);
        if(!value) return result(convert(a[3]));
    }
    check(value,"必須の設定項目がありません");
    checkType(*value,type);
    return result(convert(*value));
}
Value validateSettings(int,Args a){
    checkRoot(a[0]);
    int count=len(a[1]);
    check(count>=1 && count<=1024,"検証規則は1～1024件必要です");
    for(int i=0;i<count;i++){
        try{
            auto& rule=at(a[1],i);
            check(len(rule)==2,"規則にはパスと型名が必要です");
            auto value=lookup(a[0],at(rule,0));
            check(value,"必須の設定項目がありません");
            checkType(*value,str(at(rule,1)));
        }catch(const runtime_error& e){
            // 設定値やキーはエラーに含めない。
            throw runtime_error("検証規則"+to_string(i+1)+": "+e.what());
        }
    }
    return hajimu_bool(true);
}

Value editPath(int n,Args a){
    checkRoot(a[0]);
    Json data=convert(a[0]);
    schema::edit(data,a[1],n==3?&a[2]:nullptr);
    return result(data);
}
Value schemaErrors(int,Args a){
    checkRoot(a[0]);
    Json data=convert(a[0]);
    return result(schema::errors(data,a[1]));
}
Value applyChanges(int,Args a){
    checkRoot(a[0]);
    int count=len(a[1]);
    check(count<=1024,"変更は1024件までです");
    // 作業用の複製だけに適用し、最終状態が制約を満たした場合のみ返す。
    Json data=convert(a[0]);
    for(int i=0;i<count;i++){
        try{
            auto& change=at(a[1],i);
            auto op=str(at(change,0));
            bool put=op=="set" || op=="設定";
            check((put || op=="remove" || op=="削除") && len(change)==(put?3:2),"変更の指定が不正です");
            schema::edit(data,at(change,1),put?&at(change,2):nullptr);
        }catch(const runtime_error& e){
            throw runtime_error("変更"+to_string(i+1)+": "+e.what());
        }
    }
    auto issues=schema::errors(data,a[2]);
    if(!issues.empty()){
        auto& first=issues.front();
        throw runtime_error("制約規則"+to_string(first["rule"].get<int>())+": "+first["message"].get<string>());
    }
    return result(data);
}

template<bool summary>
Value difference(int,Args a){
    checkRoot(a[0]);
    check(a[0].type==a[1].type,"差分元と差分先の最上位の型が違います");
    Json before=convert(a[0]),after=convert(a[1]);
    review::Report report;
    report.compare(&before,&after,summary);
    return result(report.rows);
}
template<bool inspect>
Value mergeThree(int,Args a){
    checkRoot(a[0]);
    check(a[0].type==a[1].type && a[0].type==a[2].type,"統合対象の最上位の型が違います");
    Json base=convert(a[0]),current=convert(a[1]),proposed=convert(a[2]);
    review::Report report;
    auto merged=report.merge(&base,&current,&proposed,inspect);
    if(inspect) return result(report.rows);
    return result(merged.value());
}
Value omitKeys(int,Args a){
    checkRoot(a[0]);
    int count=len(a[1]);
    check(count>=1 && count<=1024,"除外キーは1～1024件必要です");
    set<string> keys;
    for(int i=0;i<count;i++){
        auto key=str(at(a[1],i));
        check(!key.empty(),"空の除外キーは使えません");
        keys.insert(review::fold(key));
    }
    Json data=convert(a[0]);
    review::omit(data,keys);
    return result(data);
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
Json decodeJson(const string& fmt,string s){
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
    return j;
}
Value decode(const string& fmt,string s){return result(decodeJson(fmt,std::move(s)));}
string encodeJson(const string& fmt,const Json& j){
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
string encode(const string& fmt,const Value& v){return encodeJson(fmt,convert(v));}
Value stringifySelected(int,Args a){
    auto fmt=formatName(str(a[0]));
    check(a[1].type==VALUE_DICT,"選択出力には辞書が必要です");
    auto selected=review::select(convert(a[1]),a[2]);
    return textValue(encodeJson(fmt,selected));
}
Value parseText(int,Args a){return decode(formatName(str(a[0])),str(a[1]));}
Value dumpText(int,Args a){return textValue(encode(formatName(str(a[0])),a[1]));}
Json loadJson(const string& path,const string& fmt){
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
    return decodeJson(fmt,std::move(s));
}
Value loadFile(int n,Args a){
    string path=str(a[0]);return result(loadJson(path,n==1?infer(path):formatName(str(a[1]))));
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
void validateSchema(Json& data,const Value& rules){
    check(data.is_object(),"設定は辞書が必要です");
    auto issues=schema::errors(data,rules);
    if(!issues.empty()){
        auto& first=issues.front();
        // 内容やキー名はエラーに漏らさない。
        throw runtime_error("制約規則"+to_string(first["rule"].get<int>())+": "+first["message"].get<string>());
    }
}
Value loadChecked(int,Args a){
    auto path=str(a[0]);auto data=loadJson(path,infer(path));validateSchema(data,a[1]);return result(data);
}
template<bool replace> Value saveChecked(int,Args a){
    auto path=str(a[0]);auto fmt=infer(path);
    checkRoot(a[1]);auto data=convert(a[1]);validateSchema(data,a[2]);
    auto bytes=encodeJson(fmt,data);
    // 保存形式で型や値が変わらないかを検査する。成功するまで書込先に一切触れない。
    auto reopened=decodeJson(fmt,bytes);validateSchema(reopened,a[2]);
    check(reopened==data,"保存形式によって設定内容が変化します");
    auto status=fs::symlink_status(fs::u8path(path));
    check(!fs::exists(status)||(replace&&fs::is_regular_file(status)),"設定保存先が不正です");
    Output out(path);out.append(bytes.data(),bytes.size());return out.finish(replace);
}

// 専用の設定履歴ディレクトリを使う。既存ファイルの書換えは行わない。
// 同じ世代の同時保存は create-only publish の勝者だけが成功する。
constexpr int maxRevisions=4096;
fs::path revisionDir(const Value& v){
    auto root=fs::u8path(str(v));
    check(fs::is_directory(fs::symlink_status(root)),"設定履歴の専用ディレクトリが必要です");
    return root;
}
fs::path revisionPath(const fs::path& root,int n){
    return root/("revision-"+to_string(n)+".yaml");
}
int revisionHead(const fs::path& root){
    // 件数と名前を制限し、欠番や既存の非通常ファイルを見逃さない。
    vector<bool> seen(maxRevisions+1,false);
    int head=0,count=0,entries=0;
    for(const auto& e:fs::directory_iterator(root)){
        check(++entries<=maxRevisions+64,"設定履歴の件数上限です");
        auto name=e.path().filename().u8string();
        if(name.rfind(".hjp-",0)==0) continue; // 別保存処理の非公開一時ファイル
        constexpr size_t prefix=9;
        check(name.rfind("revision-",0)==0 && name.size()>prefix+5 &&
              name.substr(name.size()-5)==".yaml","専用ディレクトリに不明な項目があります");
        auto digits=name.substr(prefix,name.size()-prefix-5);
        check(digits.size()<=4 && digits.front()!='0' &&
              all_of(digits.begin(),digits.end(),[](char c){return c>='0'&&c<='9';}),
              "履歴の名前が不正です");
        int n=stoi(digits);
        check(n<=maxRevisions&&!seen[n]&&fs::is_regular_file(e.symlink_status()),"履歴の項目が不正です");
        seen[n]=true;head=max(head,n);++count;
    }
    check(count==head,"設定履歴に欠番があります");
    return head;
}
Json verifiedRevision(const fs::path& root,int n,const Value& rules){
    auto path=revisionPath(root,n);
    check(fs::is_regular_file(fs::symlink_status(path)),"履歴ファイルが不正です");
    auto doc=loadJson(path.u8string(),"yaml");
    check(doc.is_object()&&doc.size()==2&&doc.contains("generation")&&doc.contains("data")&&
          doc["generation"].is_number_integer()&&doc["generation"]==n,
          "履歴世代が一致しません");
    validateSchema(doc["data"],rules);
    return doc;
}
Value revisionRead(int,Args a){
    auto root=revisionDir(a[0]);auto n=integer(a[1],0,maxRevisions);
    auto head=revisionHead(root);
    if(n==0)n=head;
    check(n>0&&n<=head,"指定履歴がありません");
    return result(verifiedRevision(root,n,a[2]));
}
Value revisionCommit(int,Args a){
    auto root=revisionDir(a[0]);auto expected=integer(a[1],0,maxRevisions-1);
    check(revisionHead(root)==expected,"設定履歴の世代が競合しました");
    if(expected>0)(void)verifiedRevision(root,expected,a[3]);
    auto data=convert(a[2]);validateSchema(data,a[3]);
    Json doc={{"generation",expected+1},{"data",data}};
    auto bytes=encodeJson("yaml",doc);
    check(decodeJson("yaml",bytes)==doc,"保存形式によって設定内容が変化します");
    // 同じ世代は上書きせず、途中失敗時も旧世代はそのまま。
    Output out(revisionPath(root,expected+1).u8string());
    out.append(bytes.data(),bytes.size());
    out.finish(false);
    return hajimu_number(expected+1);
}
}
PLUGIN("hajimu_config",
    API("設定履歴読込","revision_read",revisionRead,3),
    API("設定履歴保存","revision_commit",revisionCommit,4),
    API("検証読込","load_checked",loadChecked,2),
    API("検証保存","save_checked",saveChecked<true>,3),
    API("検証新規保存","save_checked_new",saveChecked<false>,3),
    API("重ね合わせ","overlay",overlay,2), API("検証","validate",validateSettings,2),
    API("型指定取得","get_typed",getTyped,3), API("既定値取得","get_or",getTyped,4),
    API("パス設定","set_path",editPath,3), API("パス削除","remove_path",editPath,2),
    API("制約違反","schema_errors",schemaErrors,2), API("一括変更","apply_changes",applyChanges,3),
    API("差分","diff",difference<false>,2), API("変更概要","diff_summary",difference<true>,2),
    API("競合一覧","merge_conflicts",mergeThree<true>,3), API("三者統合","merge_three_way",mergeThree<false>,3),
    API("項目除外","omit_keys",omitKeys,2), API("選択出力","stringify_selected",stringifySelected,3),
    API("解析","parse",parseText,2), API("文字列化","stringify",dumpText,2),
    API("読む","load",loadFile,1), API("保存","save",saveFile<true>,2),
    API("形式読込","read",loadFile,2), API("形式保存","write",saveFile<true>,3),
    API("新規保存","save_new",saveFile<false>,2),
    API("形式新規保存","write_new",saveFile<false>,3))
