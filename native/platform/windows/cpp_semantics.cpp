#include "core/cpp_plan_semantics.hpp"
#include "platform/windows/state_store.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <mutex>
#include <type_traits>

namespace lgaed::curriculum::cpp_plan {
namespace {
// Narrow, late-bound subset of the public clang-c/Index.h ABI. No Clang
// headers/libraries in the application build and no global DLL search path.
namespace cx {
struct Cursor { unsigned kind; int extra; const void* data[3]; };
struct Range { const void* data[2]; unsigned begin,end; };
struct Location { const void* data[2]; unsigned offset; };
struct File {const char* name; const char* contents; unsigned long size;};
struct String { const void* data; unsigned flags; };
struct Type { int kind; void* data[2]; };
using Visitor=unsigned(*)(Cursor,Cursor,void*);
enum Kind : unsigned { Var=9, Param=10, Unexposed=100, Ref=101, Call=103,
    IntegerLiteral=106, FloatingLiteral=107, CharacterLiteral=110, Paren=111, Unary=112, Binary=114,
    CStyleCast=117, StaticCast=124, FunctionalCast=128, BoolLiteral=130,
    StringLiteral=109, Compound=115, Conditional=116, InitList=119, Return=214, Macro=502 };
#define LGAED_ANALYZER(version,bytes,hash) \
    constexpr auto root="C:\\LGAED-Dep\\Clang\\" version "\\"; \
    constexpr auto digest=hash; constexpr auto binary_size=bytes;
#include "core/cpp_plan_analyzer.inc"
#undef LGAED_ANALYZER
// Keep a read-only handle through LoadLibraryEx. Verification must not
// allocate a second copy of the entire compiler library in the reader.
HMODULE load_verified_library(){
    struct Resources {
        HANDLE file=INVALID_HANDLE_VALUE;
        BCRYPT_ALG_HANDLE algorithm=nullptr;
        BCRYPT_HASH_HANDLE hash=nullptr;
        ~Resources(){
            if(hash)BCryptDestroyHash(hash);
            if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
            if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        }
    } r;
    const auto path=std::filesystem::path(root)/L"libclang.dll";
    r.file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                       OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    LARGE_INTEGER size{};
    if(r.file==INVALID_HANDLE_VALUE||!GetFileSizeEx(r.file,&size)||size.QuadPart!=binary_size||
       BCryptOpenAlgorithmProvider(&r.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0||
       BCryptCreateHash(r.algorithm,&r.hash,nullptr,0,nullptr,0,0)<0)return nullptr;
    std::array<UCHAR,32768> chunk;
    for(auto left=size.QuadPart;left>0;){
        DWORD count=0;
        if(!ReadFile(r.file,chunk.data(),static_cast<DWORD>(chunk.size()),&count,nullptr)||
           !count||count>left||BCryptHashData(r.hash,chunk.data(),count,0)<0)return nullptr;
        left-=count;
    }
    std::array<UCHAR,32> bytes{};
    if(BCryptFinishHash(r.hash,bytes.data(),static_cast<ULONG>(bytes.size()),0)<0)return nullptr;
    constexpr char hex[]="0123456789abcdef";
    std::string actual;
    for(const auto byte:bytes){actual+=hex[byte>>4];actual+=hex[byte&15];}
    if(actual!=digest)return nullptr;
    return LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
}
struct Api {
    HMODULE dll=nullptr;
    template<class T> auto bind(const char* name)const {
        // The function signatures and enums here are pinned to the checked DLL.
        const auto pointer=GetProcAddress(dll,name);
        if(!pointer)throw std::runtime_error("libclang API");
        return std::bit_cast<T*>(pointer);
    }
#define CX_API(ret,name,...) decltype(static_cast<ret(*)(__VA_ARGS__)>(nullptr)) name=nullptr
    CX_API(void*,createIndex,int,int);
    CX_API(void,disposeIndex,void*);
    CX_API(void*,parseTranslationUnit,void*,const char*,const char* const*,int,File*,unsigned,unsigned);
    CX_API(void,disposeTranslationUnit,void*);
    CX_API(unsigned,getNumDiagnostics,void*);
    CX_API(void*,getDiagnostic,void*,unsigned);
    CX_API(unsigned,getDiagnosticSeverity,void*);
    CX_API(void,disposeDiagnostic,void*);
    CX_API(unsigned,visitChildren,Cursor,Visitor,void*);
    CX_API(Cursor,getTranslationUnitCursor,void*);
    CX_API(Cursor,getCursorReferenced,Cursor);
    CX_API(String,getCursorUSR,Cursor);
    CX_API(Type,getPointeeType,Type);
    CX_API(Type,getCursorResultType,Cursor);
    CX_API(unsigned,isConstQualifiedType,Type);
    CX_API(int,Cursor_getNumArguments,Cursor);
    CX_API(int,Location_isInSystemHeader,Location);
    CX_API(Cursor,getCursorSemanticParent,Cursor);
    CX_API(int,Cursor_hasVarDeclGlobalStorage,Cursor);
    CX_API(unsigned,getNumOverloadedDecls,Cursor);
    CX_API(Cursor,getOverloadedDecl,Cursor,unsigned);
    CX_API(Type,getCursorType,Cursor);
    CX_API(Type,getCanonicalType,Type);
    CX_API(String,getTypeSpelling,Type);
    CX_API(unsigned,getCursorUnaryOperatorKind,Cursor);
    CX_API(unsigned,getCursorBinaryOperatorKind,Cursor);
    CX_API(Range,getCursorExtent,Cursor);
    CX_API(Location,getCursorLocation,Cursor);
    CX_API(Location,getRangeStart,Range);
    CX_API(Location,getRangeEnd,Range);
    CX_API(int,Location_isFromMainFile,Location);
    CX_API(void,getExpansionLocation,Location,void**,unsigned*,unsigned*,unsigned*);
    CX_API(String,getCursorSpelling,Cursor);
    CX_API(const char*,getCString,String);
    CX_API(void,disposeString,String);
#undef CX_API
    Api(){
        dll=load_verified_library();
        if(!dll)return;
        try{
#define CX_BIND(name) name=bind<std::remove_pointer_t<decltype(name)>>("clang_" #name)
            CX_BIND(createIndex);CX_BIND(disposeIndex);CX_BIND(parseTranslationUnit);
            CX_BIND(disposeTranslationUnit);CX_BIND(getNumDiagnostics);CX_BIND(getDiagnostic);
            CX_BIND(getDiagnosticSeverity);CX_BIND(disposeDiagnostic);CX_BIND(visitChildren);
            CX_BIND(getTranslationUnitCursor);CX_BIND(getCursorReferenced);CX_BIND(getCursorType);
            CX_BIND(getCursorSemanticParent);CX_BIND(getCanonicalType);CX_BIND(getTypeSpelling);
            CX_BIND(getCursorUSR);CX_BIND(getPointeeType);CX_BIND(getCursorResultType);
            CX_BIND(isConstQualifiedType);CX_BIND(Cursor_getNumArguments);CX_BIND(Location_isInSystemHeader);
            CX_BIND(Cursor_hasVarDeclGlobalStorage);CX_BIND(getNumOverloadedDecls);CX_BIND(getOverloadedDecl);
            CX_BIND(getCursorExtent);CX_BIND(getCursorLocation);CX_BIND(getRangeStart);
            CX_BIND(getCursorUnaryOperatorKind);CX_BIND(getCursorBinaryOperatorKind);
            CX_BIND(getRangeEnd);CX_BIND(Location_isFromMainFile);CX_BIND(getExpansionLocation);
            CX_BIND(getCursorSpelling);CX_BIND(getCString);CX_BIND(disposeString);
#undef CX_BIND
        }catch(...){FreeLibrary(dll);dll=nullptr;}
    }
    ~Api(){if(dll)FreeLibrary(dll);}
    unsigned offset(Location loc)const{
        unsigned value=0;getExpansionLocation(loc,nullptr,nullptr,nullptr,&value);return value;
    }
    std::string string_value(String name)const{
        const auto ptr=getCString(name);
        std::string out=ptr?ptr:"";disposeString(name);return out;
    }
    std::string spelling(Cursor cur)const{return string_value(getCursorSpelling(cur));}
    std::string symbol(Cursor cur)const{return string_value(getCursorUSR(cur));}
};
struct Node {
    Cursor cursor;
    unsigned first,last,id;
    std::vector<unsigned> children;
};
struct Tree {
    const Api& api;
    SemanticUnit& result;
    std::vector<Node> nodes;
    struct Visit {Tree& tree; unsigned parent,depth;};
    static unsigned child(Cursor cur,Cursor,void* data)noexcept{
        auto& ctx=*static_cast<Visit*>(data);
        auto& tree=ctx.tree;
        try {
            const auto& a=tree.api;
            const auto loc=a.getCursorLocation(cur);
            if(!a.Location_isFromMainFile(loc))return 1;
            if(ctx.depth>=160||tree.nodes.size()>=65536)return 0;
            const auto range=a.getCursorExtent(cur);
            const auto first=a.offset(a.getRangeStart(range)),last=a.offset(a.getRangeEnd(range));
            if(cur.kind==Macro){tree.result.macros.insert(first);return 1;}
            auto& nodes=tree.nodes;
            const auto index=static_cast<unsigned>(nodes.size());
            nodes[ctx.parent].children.push_back(index);
            const auto decl=cur.kind==Ref?a.getCursorLocation(a.getCursorReferenced(cur)):loc;
            nodes.push_back({cur,first,last,a.Location_isFromMainFile(decl)?a.offset(decl):0u,{}});
            Visit sub{tree,index,ctx.depth+1};
            return a.visitChildren(cur,child,&sub)?0u:1u;
        } catch(...){return 0;}
    }
    // Follow value edges only. A predicate does not produce its branch's
    // literal. Inserting a literal under an if must not acquire the guard's ID.
    using Ids=std::set<unsigned>;
    std::map<unsigned,Ids> definitions;
    std::set<unsigned> constant_copies,choices;
    static unsigned result_id(unsigned index){return 0x20000000u+index;}
    std::string qualified(Cursor declaration)const{
        if(declaration.kind!=8)return {}; // CXCursor_FunctionDecl
        auto name=api.spelling(declaration);
        for(auto parent=api.getCursorSemanticParent(declaration);parent.kind==22;
            parent=api.getCursorSemanticParent(parent)){
            const auto part=api.spelling(parent);
            if(!part.empty())name=part+"::"+name;
        }
        return name;
    }
    // A declaration in a header and a definition in another unit share
    // the same USR. Names alone cannot disambiguate overloads.
    void definition(const Node& n){
        SemanticUnit::Definition fn{api.symbol(n.cursor),0,0,{},false};
        const auto body=std::ranges::find_if(n.children,[&](unsigned i){return nodes[i].cursor.kind==202;});
        if(body==n.children.end())return;
        fn.first=nodes[*body].first;fn.last=nodes[*body].last;
        if(fn.last<=fn.first)return;
        const auto type=api.getCanonicalType(api.getCursorResultType(n.cursor));
        SemanticUnit::Signature signature{qualified(n.cursor),api.string_value(api.getTypeSpelling(type)),fn.symbol,{}};
        for(auto child:n.children){
            const auto& x=nodes[child];
            if(x.cursor.kind!=Param)continue;
            auto t=api.getCanonicalType(api.getCursorType(x.cursor));
            signature.parameters.emplace_back(api.string_value(api.getTypeSpelling(t)),api.spelling(x.cursor));
            const bool reference=t.kind==103;
            if(reference)t=api.getPointeeType(t);
            fn.parameters.push_back({x.id,reference,reference&&!api.isConstQualifiedType(t)});
        }
        result.signatures.emplace(fn.first,std::move(signature));
        // Only void or integral results are instrumentable as scalar helpers.
        if(fn.symbol.empty()||type.kind<2||type.kind>20)return;
        fn.scalar=type.kind!=2;
        result.definitions.push_back(std::move(fn));
    }
    unsigned argument_object(unsigned index)const{
        while(nodes[index].children.size()==1&&(nodes[index].cursor.kind==100||
              nodes[index].cursor.kind==111||nodes[index].cursor.kind==InitList))
            index=nodes[index].children.front();
        const auto& x=nodes[index];
        return x.cursor.kind==Ref?result.underlying(x.id):0;
    }
    // Unlike dependency sets, an origin is ONE actual declaration. Keep
    // object identity through references, never through a value copy or an
    // arbitrary expression which merely mentions the requested object.
    SemanticUnit::ArgumentOrigin origin(unsigned index,std::string_view source,
            const std::map<unsigned,Cursor>& declarations)const{
        using Origin=SemanticUnit::ArgumentOrigin;
        auto kind=[&](unsigned i){return api.getCanonicalType(api.getCursorType(nodes[i].cursor)).kind;};
        for(;;){
            const auto& n=nodes[index];
            const auto k=n.cursor.kind;
            if(n.first>=n.last||n.last>source.size())return {};
            const auto macro=result.macros.lower_bound(n.first);
            if(macro!=result.macros.end()&&*macro<n.last)return {};
            if(n.children.size()==1){
                const auto inner=n.children.front();
                if(k==Unexposed||k==Paren||k==InitList||
                   ((k==StaticCast||k==FunctionalCast||k==CStyleCast)&&kind(index)==kind(inner))||
                   (k==Unary&&api.getCursorUnaryOperatorKind(n.cursor)==7)){ // unary +
                    index=inner;continue;
                }
            }
            if(k==IntegerLiteral||k==BoolLiteral||k==CharacterLiteral||k==FloatingLiteral){
                Origin out;
                out.kind=Origin::Literal;
                // Only quote short, actual numeric tokens from the submission.
                const auto text=source.substr(n.first,n.last-n.first);
                if(text.size()<=32&&std::ranges::all_of(text,[](char c){
                    return (c>='0'&&c<='9')||c=='.'||c=='\'';
                }))out.name=text;
                return out;
            }
            if(k==Binary||k==Compound){
                // Assignments, comma expressions and conditionals can yield
                // an lvalue. Only ordinary arithmetic proves a computed value.
                const auto op=api.getCursorBinaryOperatorKind(n.cursor);
                if(k==Binary&&op>=3&&op<=21){Origin out;out.kind=Origin::Computed;return out;}
                return {};
            }
            if(k==Call){
                const auto called=api.getCursorReferenced(n.cursor);
                if(called.kind==8){
                    const auto type=api.getCanonicalType(api.getCursorResultType(called));
                    if(type.kind>=3&&type.kind<=23){Origin out;out.kind=Origin::Computed;return out;}
                }
            }
            if(k!=Ref)return {};
            auto decl=api.getCursorReferenced(n.cursor);
            if(const auto target=declarations.find(n.id);target!=declarations.end())decl=target->second;
            const auto location=api.getCursorLocation(decl);
            const auto id=api.Location_isFromMainFile(location)?api.offset(location):0u;
            if(decl.kind!=Var&&decl.kind!=Param)return {};
            const auto type=api.getCanonicalType(api.getCursorType(decl));
            // A reference parameter cannot tell us the cv-qualification of
            // its referent. Do not transfer const from an alias to its target.
            if(type.kind==103||type.kind==104)return {};
            Origin out;
            out.kind=Origin::Object;
            out.name=api.spelling(decl);
            out.symbol=api.symbol(decl);
            out.constant=api.isConstQualifiedType(type)!=0;
            out.declaration=id;
            out.local=decl.kind==Var&&id&&api.getCursorSemanticParent(decl).kind==8;
            if(out.symbol.empty()&&!id)return {};
            return out;
        }
    }
    // Resolve the declaration through Clang. An alias changes the written
    // qualification but leaves the identity of the called function intact.
    void resolve_sites(std::string_view source){
        struct Import {std::string name;unsigned start,end;};
        std::vector<Import> imports;
        std::map<unsigned,Cursor> objects_by_id;
        std::map<std::size_t,unsigned> pending;
        for(unsigned i=1;i<nodes.size();++i){
            const auto& n=nodes[i];
            if(n.cursor.kind==8)definition(n);
            if(n.cursor.kind==Var&&n.id){
                const auto type=api.getCanonicalType(api.getCursorType(n.cursor)).kind;
                if(type==103||type==104){
                    // Parentheses and single-element braced reference
                    // bindings designate the same object. A returned int
                    // bound to const& keeps its original lifetime: only
                    // associate its result node, never wrap the initializer.
                    if(n.children.empty())continue;
                    auto target=n.children.back();
                    while(nodes[target].children.size()==1&&
                          (nodes[target].cursor.kind==100||nodes[target].cursor.kind==111||
                           nodes[target].cursor.kind==InitList))target=nodes[target].children.front();
                    // Keep a cursor even for a direct alias of an object from
                    // a header (no local offset). A converting reference can
                    // instead bind a temporary and must not inherit identity.
                    const auto& initial=nodes[target];
                    if(initial.cursor.kind==Ref){
                        const auto pointee=api.getPointeeType(api.getCanonicalType(api.getCursorType(n.cursor)));
                        if(api.getCanonicalType(pointee).kind==api.getCanonicalType(api.getCursorType(initial.cursor)).kind){
                            const auto found=objects_by_id.find(initial.id);
                            objects_by_id[n.id]=found==objects_by_id.end()?
                                api.getCursorReferenced(initial.cursor):found->second;
                        }
                    }
                    if(nodes[target].cursor.kind==Ref&&nodes[target].id)
                        result.aliases[n.id]=result.underlying(nodes[target].id);
                    else if(nodes[target].cursor.kind==Call)
                        result.aliases[n.id]=result_id(target);
                    else result.opaque_bindings.insert(n.first);
                    continue;
                }
                const int storage=api.Cursor_hasVarDeclGlobalStorage(n.cursor);
                if(storage==0)result.automatic.insert(n.id); // includes for- and if-initializers
                else if(storage==1)result.nonlocal.insert(n.id);
            }
            if(n.cursor.kind!=202)continue; // direct children of a compound statement
            for(auto j:n.children){
                const auto& stmt=nodes[j];
                // Mark a statement only where a preceding instruction is
                // safe. A while condition or a nested unbraced selection
                // may execute repeatedly without entering a new block.
                if(!stmt.last||stmt.last>source.size())continue;
                const auto record=[&](const Node& decl){
                    if(decl.cursor.kind==Var&&decl.id&&api.Cursor_hasVarDeclGlobalStorage(decl.cursor)==0)
                        result.origin_starts[decl.id]=stmt.first;
                };
                if(stmt.cursor.kind==205||stmt.cursor.kind==206||stmt.cursor.kind==209){ // if, switch, for
                    if(!stmt.children.empty()){
                        const auto& init=nodes[stmt.children.front()];
                        if(init.cursor.kind==231)for(auto part:init.children)record(nodes[part]);
                        else if(stmt.cursor.kind!=209)record(init);
                    }
                }
                if(stmt.cursor.kind!=231)continue;
                for(auto k:stmt.children){
                    const auto& decl=nodes[k];
                    if(decl.cursor.kind==35){ // a block-local using-declaration
                        const auto declarations=api.getCursorReferenced(decl.cursor);
                        for(unsigned d=0;d<api.getNumOverloadedDecls(declarations);++d)
                            imports.push_back({qualified(api.getOverloadedDecl(declarations,d)),stmt.last,n.last});
                        continue;
                    }
                    if(decl.cursor.kind!=Var||!decl.id)continue;
                    const auto type=api.getCanonicalType(api.getCursorType(decl.cursor)).kind;
                    if(type==103||type==104)continue;
                    if(api.Cursor_hasVarDeclGlobalStorage(decl.cursor)!=0)continue;
                    result.origin_starts[decl.id]=stmt.first;
                    if(type>=8&&type<=20)result.lifetimes[stmt.first].push_back(decl.id);
                    if(source[stmt.last-1]==';'){
                        const auto name=api.spelling(decl.cursor);
                        if(!name.empty())result.vector_owners[stmt.last].push_back(name);
                    }
                }
            }
        }
        for(unsigned i=1;i<nodes.size();++i){
            const auto& n=nodes[i];
            if(n.cursor.kind!=Call||n.children.empty()||n.first>=n.last||n.last>source.size())continue;
            auto callee=n.children.front();
            while((nodes[callee].cursor.kind==100||nodes[callee].cursor.kind==111)&&
                   nodes[callee].children.size()==1)callee=nodes[callee].children.front();
            const auto& ref=nodes[callee];
            if(ref.cursor.kind!=Ref||ref.first>=ref.last||ref.last>source.size())continue;
            const auto declaration=api.getCursorReferenced(ref.cursor);
            const auto name=qualified(declaration);
            if(name.empty()){
                if((declaration.kind==Var||declaration.kind==Param)&&
                   api.getCanonicalType(api.getCursorType(declaration)).kind==101)
                    result.indirect_calls.push_back({n.first,n.last,{}});
                continue;
            }
            // NamespaceRef includes namespace aliases. A leading global
            // qualifier also counts, unlike a separator inside a comment.
            const bool spelled=source.substr(ref.first,2)=="::"||
                std::ranges::any_of(ref.children,[&](unsigned child){return nodes[child].cursor.kind==46;});
            const bool imported=!spelled&&std::ranges::any_of(imports,[&](const auto& use){
                return use.start<=n.first&&n.last<=use.end&&use.name==name;
            });
            result.invocations.push_back({n.first,n.last,result_id(i),ref.first,name,spelled,imported,{},{}});
            if(api.Location_isInSystemHeader(api.getCursorLocation(declaration))||name.starts_with("std::"))continue;
            auto& call=result.invocations.back();
            call.symbol=api.symbol(declaration);
            if(call.symbol.empty())continue;
            result.call_inputs.try_emplace(call.object);
            pending.emplace(result.invocations.size()-1,i);
        }
        // Collect actuals only after nested invocations have a result ID.
        for(const auto& [pos,index]:pending){
            auto& call=result.invocations[pos];
            const auto& expr=nodes[index];
            auto& fallback=result.call_inputs.at(call.object);
            for(std::size_t i=1;i<expr.children.size();++i){
                const auto arg=expr.children[i];
                auto sources=inputs(arg,false);
                fallback.insert(sources.begin(),sources.end());
                call.arguments.push_back({argument_object(arg),std::move(sources),origin(arg,source,objects_by_id)});
            }
            if(api.Cursor_getNumArguments(expr.cursor)!=static_cast<int>(call.arguments.size()))
                call.symbol.clear();
        }
    }
    Ids inputs(unsigned index,bool expand=true){
        const auto& n=nodes[index];
        Ids ids;
        if(n.cursor.kind==Binary&&n.children.size()==2&&api.getCursorBinaryOperatorKind(n.cursor)==33)
            return inputs(n.children.back(),expand); // built-in comma discards the first value
        if(!expand&&n.cursor.kind==Call){
            const auto id=result_id(index);
            // The executed return supplies its value. Automatically
            // including all arguments would revive discarded ones.
            if(result.call_inputs.contains(id))return {id};
            ids.insert(id);
        }
        if(n.cursor.kind==Ref&&n.id){
            ids.insert(result.underlying(n.id));
            if(const auto it=definitions.find(n.id);it!=definitions.end()&&(expand||constant_copies.contains(n.id)))
                ids.insert(it->second.begin(),it->second.end());
        }
        // A short circuit must not import a contribution from the
        // unexecuted right side, or from a previous evaluation of it.
        if(!expand&&n.cursor.kind==Binary&&n.children.size()==2){
            const auto op=api.getCursorBinaryOperatorKind(n.cursor);
            if(op==20||op==21){ // built-in && and ||
                const auto choice=0x40000000u+index;
                if(choices.insert(index).second)for(auto arm:n.children){
                    const auto& v=nodes[arm];
                    auto selected=inputs(arm,false);
                    if(arm==n.children.back())selected.insert(choice);
                    result.transfers.push_back({v.first,v.last,choice,std::move(selected)});
                }
                return {choice};
            }
        }
        // The condition selects an operand but does not contribute a value.
        // A synthetic node receives only the operands of the executed arm.
        if(!expand&&n.cursor.kind==Conditional&&n.children.size()==3){
            const auto choice=0x40000000u+index;
            if(choices.insert(index).second){
                for(auto arm:{n.children[1],n.children[2]}){
                    const auto& v=nodes[arm];
                    auto selected=inputs(arm,false);
                    result.transfers.push_back({v.first,v.last,choice,std::move(selected)});
                }
            }
            return {choice};
        }
        for(auto i:n.children){
            if(n.cursor.kind==Conditional&&i==n.children.front())continue;
            auto nested=inputs(i,expand);
            ids.insert(nested.begin(),nested.end());
        }
        return ids;
    }
    // An initializer-list is not an expression that can be passed to a
    // function template. Instrument its scalar operand in place, preserving
    // braces, conversions and evaluation order in the submitted program.
    unsigned scalar_operand(unsigned index)const{
        while(nodes[index].cursor.kind==InitList&&nodes[index].children.size()==1)
            index=nodes[index].children.front();
        return index;
    }
    void extract(std::string_view source){
        resolve_sites(source);
        std::set<unsigned> initialized;
        for(unsigned i=1;i<nodes.size();++i){
            const auto& n=nodes[i];
            const auto kind=n.cursor.kind;
            if(kind==Param)initialized.insert(n.id);
            if(kind==Var&&!n.children.empty()){
                initialized.insert(n.id);
                definitions[n.id]=inputs(i);
                const auto& init=nodes[n.children.back()];
                const auto type=api.getCanonicalType(api.getCursorType(n.cursor)).kind;
                if(n.first<init.first&&init.last<=source.size()&&
                   source.substr(n.first,init.first-n.first).find("constexpr")!=source.npos)
                    constant_copies.insert(n.id);
                if(type>=8&&type<=20&&init.first<init.last&&init.last<=source.size()&&
                   n.first<init.first&&!constant_copies.contains(n.id)){
                    const auto rhs=scalar_operand(n.children.back());
                    // The implicit range-for initializer points at the
                    // colon token. It is not a written C++ expression.
                    if(nodes[rhs].first<source.size()&&source[nodes[rhs].first]!='{'&&
                       (!definitions[n.id].empty()||nodes[rhs].cursor.kind==Call)&&
                       source.substr(nodes[rhs].first,nodes[rhs].last-nodes[rhs].first)!=":")
                        result.transfers.push_back({nodes[rhs].first,nodes[rhs].last,n.id,inputs(rhs,false)});
                }
                // Enclosing declaration of each possible constexpr producer.
                for(auto j=i+1;j<nodes.size()&&nodes[j].first<n.last;++j)
                    if(nodes[j].cursor.kind==Call){
                        result.initializers[nodes[j].first]=n.id;
                        if(constant_copies.contains(n.id))result.constant_calls.insert(nodes[j].first);
                    }
            }
            if(kind==Return&&!n.children.empty()){
                const auto& operand=nodes[n.children.front()];
                result.returns.push_back({operand.first,operand.last,inputs(i)});
                const auto rhs=scalar_operand(n.children.front());
                const auto& v=nodes[rhs];
                if(v.cursor.kind!=InitList&&v.first<v.last)
                    result.returned_values.push_back({v.first,v.last,inputs(rhs,false)});
            }
            if(kind==Call&&n.children.size()>=2&&api.spelling(n.cursor)=="operator<<"){
                const auto arg=n.children.back();
                const auto& v=nodes[arg];
                const int type=api.getCanonicalType(api.getCursorType(v.cursor)).kind;
                auto operand=arg;
                while(nodes[operand].cursor.kind==100&&nodes[operand].children.size()==1)
                    operand=nodes[operand].children.front(); // implicit conversions
                const auto& expression=nodes[operand];
                const bool decimal=expression.cursor.kind==Call&&api.spelling(expression.cursor)=="to_string"&&
                    api.spelling(api.getCursorSemanticParent(api.getCursorReferenced(expression.cursor)))=="std";
                if(v.first<v.last&&((type>=8&&type<=20)||decimal||expression.cursor.kind==StringLiteral))
                    result.insertions.push_back({v.first,v.last,inputs(arg,false)});
            }
            if((kind!=Unary&&kind!=Binary&&kind!=Compound)||n.children.empty())continue;
            if(kind==Unary){
                // CXUnaryOperator_PostInc, PostDec, PreInc and PreDec.
                const auto opcode=api.getCursorUnaryOperatorKind(n.cursor);
                if(opcode<1||opcode>4)continue;
            }
            // CXBinaryOperator_Assign. Cursor spelling is optional here too.
            if(kind==Binary&&api.getCursorBinaryOperatorKind(n.cursor)!=22)continue;
            auto target=n.children.front();
            while(nodes[target].cursor.kind==111&&nodes[target].children.size()==1)
                target=nodes[target].children.front();
            const auto& lhs=nodes[target];
            if(lhs.cursor.kind!=Ref||!lhs.id){
                result.unsupported_writes.insert(n.first);continue;
            }
            // A direct read of the previous value on the RHS also establishes
            // that the original assignment requires an initialized object.
            const auto reads=[&](auto&& self,unsigned k)->bool{
                const auto& r=nodes[k];
                if(r.cursor.kind==Ref)return r.id==lhs.id;
                if(r.cursor.kind==Conditional||r.cursor.kind==Call||r.cursor.kind==Unary)return false;
                if(r.cursor.kind==Binary&&api.getCursorBinaryOperatorKind(r.cursor)>=20)return false;
                return std::ranges::any_of(r.children,[&](auto child){return self(self,child);});
            };
            const bool readable=initialized.contains(lhs.id)||(kind==Binary&&reads(reads,n.children.back()));
            result.stores.emplace(lhs.first,SemanticUnit::Write{lhs.id,readable});
            if((kind==Binary||kind==Compound)&&n.children.size()==2){
                const auto rhs=scalar_operand(n.children.back());
                const auto& v=nodes[rhs];
                if(kind==Binary&&v.cursor.kind==InitList&&v.children.empty()){
                    result.clears.push_back({n.first,n.last,result.underlying(lhs.id)});
                }else if(v.first<v.last&&v.last<=source.size()&&source[v.first]!='{'){
                    auto dependencies=inputs(rhs,false);
                    if(kind==Compound)dependencies.insert(result.underlying(lhs.id));
                    result.transfers.push_back({v.first,v.last,result.underlying(lhs.id),std::move(dependencies),kind==Compound});
                }
                definitions[lhs.id].merge(inputs(rhs));
            }
        }
    }
};
} // namespace cx

bool parse(SemanticUnit& result,const CppProjectFiles& files,const std::string& path){
    // resolve_unit holds the gate. Do not cache a failed load across retries.
    static std::unique_ptr<cx::Api> loaded;
    if(!loaded||!loaded->dll)loaded=std::make_unique<cx::Api>();
    const auto& api=*loaded;
    if(!api.dll)return false;
    std::vector<std::string> names;
    std::vector<cx::File> sources;
    names.reserve(files.size());
    const char* main=nullptr;
    for(const auto& [file,source]:files){
        auto name=std::string(cx::root)+(file.empty()?"main.cpp":file);
        std::replace(name.begin(),name.end(),'/','\\');
        names.push_back(std::move(name));
        sources.push_back({names.back().c_str(),source.data(),static_cast<unsigned long>(source.size())});
        if(file==path)main=sources.back().name;
    }
    if(!main)return false;
    // Unsaved project files share the same include root as the /I option in MSVC.
    const char* args[]={"-I",cx::root,"-xc++","-std=c++23","-target","x86_64-pc-windows-msvc",
        "-fms-compatibility-version=19.52","-fno-modules","-fsyntax-only","-ferror-limit=5"};
    struct Session {
        const cx::Api& api;
        void* index;
        void* tu;
        ~Session(){if(tu)api.disposeTranslationUnit(tu);if(index)api.disposeIndex(index);}
    } session{api,api.createIndex(0,0),nullptr};
    if(!session.index)return false;
    session.tu=api.parseTranslationUnit(session.index,main,args,static_cast<int>(std::size(args)),
        sources.data(),static_cast<unsigned>(sources.size()),1u|512u);
    if(!session.tu)return false;
    for(unsigned i=0;i<api.getNumDiagnostics(session.tu);++i){
        const auto diag=api.getDiagnostic(session.tu,i);
        const auto severity=api.getDiagnosticSeverity(diag);
        api.disposeDiagnostic(diag);
        if(severity>=3)return false;
    }
    cx::Tree tree{api,result,{},{},{},{}};
    const auto unit=api.getTranslationUnitCursor(session.tu);
    tree.nodes.push_back({unit,0,0,0,{}});
    cx::Tree::Visit visit{tree,0,0};
    if(api.visitChildren(unit,cx::Tree::child,&visit))return false;
    tree.extract(std::ranges::find(files,path,&CppProjectFiles::value_type::first)->second);
    return true;
}
} // namespace

std::shared_ptr<const SemanticUnit> resolve_unit(const CppProjectFiles& files,const std::string& path){
    // Revalidation on the UI thread uses the worker's exact immutable facts.
    // The tool version, parsing flags and Windows installation are process-local.
    static std::mutex gate;
    static std::map<std::string,std::shared_ptr<const SemanticUnit>> cache;
    std::string identity;
    const auto part=[&](const std::string& s){identity+=std::to_string(s.size())+":"+s;};
    part(path);
    for(const auto& [name,source]:files){part(name);part(source);}
    auto key=state::sha256(identity);
    std::lock_guard lock(gate);
    if(const auto it=cache.find(key);it!=cache.end())return it->second;
    auto facts=std::make_shared<SemanticUnit>();
    try {facts->valid=parse(*facts,files,path);}catch(...){return facts;}
    if(facts->valid){
        if(cache.size()>=8)cache.erase(cache.begin());
        cache.emplace(key,facts);
    }
    return facts;
}
} // namespace lgaed::curriculum::cpp_plan
