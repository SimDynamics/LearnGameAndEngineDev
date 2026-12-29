#pragma once

#include "core/cpp_function_signature_check.hpp"

namespace lgaed::curriculum::cpp_vector_origin {

// Only the private execution uses these types. The original translation unit
// and the isolated signature/behavior test both use the real std::vector<int>.
// A receipt belongs to a return event, never to an allocation or to the
// numerical contents of the vector. Copies of elements retain their position.
inline std::string make_integer_observer(std::string_view extra_members={}) {
    std::string result=R"CPP(
using Id = ::std::size_t;
// Carry the receipt through private int locals, parameters and return values.
// A second value follows the same arithmetic with this position incremented
// by one. Cancellation (such as x-x or x*0) must not tag an unrelated number.
struct Element {
    int value{};
    Id origin{}, offset{};
    int alternate{};
    constexpr Element() = default;
    constexpr Element(int n) : value(n) {}
)CPP";
    result+=extra_members;
    result+=R"CPP(    constexpr operator int() const { return value; }
    inline static void (*on_read)(::std::istream&, Element&)=nullptr;
    friend ::std::istream& operator>>(::std::istream& input, Element& e) {
        e.origin=0;
        if ((input >> e.value) && on_read) on_read(input,e);
        return input;
    }
    template<class Operation>
    static constexpr Element calculate(Element a, Element b, Operation op, bool divide=false) {
        Element result(op(a.value,b.value));
        if ((!a.origin && !b.origin) ||
            (a.origin && b.origin && (a.origin!=b.origin || a.offset!=b.offset))) return result;
        const long long x=a.origin ? a.alternate : a.value;
        const long long y=b.origin ? b.alternate : b.value;
        if (divide && !y) return result;
        const auto alternate=op(x,y);
        if (alternate==result.value || !::std::in_range<int>(alternate)) return result;
        const auto& source=a.origin ? a : b;
        result.origin=source.origin;
        result.offset=source.offset;
        result.alternate=static_cast<int>(alternate);
        return result;
    }
    template<class T> static constexpr bool operand =
        ::std::is_same_v<T,int> || ::std::is_same_v<T,Element>;
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator+(A a,B b) { return calculate(a,b,::std::plus<>{}); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator-(A a,B b) { return calculate(a,b,::std::minus<>{}); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator*(A a,B b) { return calculate(a,b,::std::multiplies<>{}); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator/(A a,B b) { return calculate(a,b,::std::divides<>{},true); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator%(A a,B b) { return calculate(a,b,::std::modulus<>{},true); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator^(A a,B b) { return calculate(a,b,::std::bit_xor<>{}); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator&(A a,B b) { return calculate(a,b,::std::bit_and<>{}); }
    template<class A,class B> requires (operand<A> && operand<B>)
    friend constexpr Element operator|(A a,B b) { return calculate(a,b,::std::bit_or<>{}); }
    constexpr Element operator-() const { return 0-*this; }
    constexpr Element operator+() const { return *this; }
    constexpr Element& operator+=(Element n) { return *this=*this+n; }
    constexpr Element& operator-=(Element n) { return *this=*this-n; }
    constexpr Element& operator*=(Element n) { return *this=*this*n; }
    constexpr Element& operator/=(Element n) { return *this=*this/n; }
    constexpr Element& operator%=(Element n) { return *this=*this%n; }
    constexpr Element& operator^=(Element n) { return *this=*this^n; }
    constexpr Element& operator&=(Element n) { return *this=*this&n; }
    constexpr Element& operator|=(Element n) { return *this=*this|n; }
    constexpr Element& operator++() { return *this+=1; }
    constexpr Element& operator--() { return *this-=1; }
    constexpr Element operator++(int) { auto old=*this; ++*this; return old; }
    constexpr Element operator--(int) { auto old=*this; --*this; return old; }
};

)CPP";
    return result;
}
inline const std::string integer_observer=make_integer_observer();
inline constexpr std::string_view observer = R"CPP(
// Iterators carry the empty range's identity too. An empty vector copied
// using begin/end otherwise has no elements on which to carry the receipt.
inline void visit_empty(Id receipt);
template<class It>
struct Cursor {
    It it{};
    Id empty_id{};
    Id* empty_destination{};
    using difference_type = ::std::ptrdiff_t;
    using value_type = Element;
    using iterator_category = ::std::random_access_iterator_tag;
    using reference = typename ::std::iterator_traits<It>::reference;
    using pointer = typename ::std::iterator_traits<It>::pointer;
    Cursor() = default;
    Cursor(It i, Id id, Id* dest=nullptr) : it(i), empty_id(id), empty_destination(dest) {}
    template<class J> requires ::std::is_convertible_v<J,It>
    Cursor(const Cursor<J>& other) : it(other.it), empty_id(other.empty_id) {}
    reference operator*() const { return *it; }
    pointer operator->() const { return ::std::to_address(it); }
    reference operator[](difference_type n) const { return it[n]; }
    Cursor& operator++() { ++it; return *this; }
    Cursor& operator--() { --it; return *this; }
    Cursor operator++(int) { auto c=*this; ++*this; return c; }
    Cursor operator--(int) { auto c=*this; --*this; return c; }
    Cursor& operator+=(difference_type n) { it+=n; return *this; }
    Cursor& operator-=(difference_type n) { it-=n; return *this; }
    friend Cursor operator+(Cursor c,difference_type n) { return c+=n; }
    friend Cursor operator+(difference_type n,Cursor c) { return c+=n; }
    friend Cursor operator-(Cursor c,difference_type n) { return c-=n; }
    friend difference_type operator-(Cursor a,Cursor b) { return a.it-b.it; }
    friend bool operator==(Cursor a,Cursor b) {
        if (a.empty_id && a.empty_id==b.empty_id) visit_empty(a.empty_id);
        return a.it==b.it;
    }
    friend auto operator<=>(Cursor a,Cursor b) { return a.it<=>b.it; }
};

class Values : public ::std::vector<Element> {
    using Base = ::std::vector<Element>;
    using Location = ::std::source_location;
    // A zero-trip loop transfers no Element. Correlate its destination
    // across witnesses by construction site, independent of allocations.
    const Location site;
    Id empty_id{};
    template<class I> static Id range_id(I, I) { return 0; }
    template<class I> static Id range_id(Cursor<I> a, Cursor<I> b) {
        return a.empty_id == b.empty_id ? a.empty_id : 0;
    }
    template<class I> static Id range_id(::std::move_iterator<I> a, ::std::move_iterator<I> b) {
        return range_id(a.base(), b.base());
    }
public:
    using iterator = Cursor<Base::iterator>;
    using const_iterator = Cursor<Base::const_iterator>;
    Values(Location at=Location::current()) : site(at) {}
    explicit Values(Id n,Element fill={},Location at=Location::current()) : Base(n,fill), site(at) {}
    Values(::std::initializer_list<Element> items,Location at=Location::current()) : Base(items), site(at) {}
    Values(const Values& v,Location at=Location::current()) : Base(v), site(at), empty_id(v.empty_id) {}
    Values& operator=(const Values& v) {
        Base::operator=(v); empty_id=v.empty_id; return *this;
    }
    Values(Values&& v,Location at=Location::current()) noexcept
        : Base(::std::move(v)), site(at), empty_id(::std::exchange(v.empty_id,0)) {}
    Values& operator=(Values&& v) noexcept {
        if (this != &v) {
            Base::operator=(::std::move(v));
            empty_id = ::std::exchange(v.empty_id,0);
        }
        return *this;
    }
    Values& operator=(::std::initializer_list<Element> entries) {
        Base::operator=(entries); empty_id=0; return *this;
    }
    Id size() const noexcept;
    Id raw_size() const noexcept { return Base::size(); }
    Id destination() const noexcept { return (Id(site.line())<<32) | site.column(); }
    bool empty() const noexcept {
        if (empty_id && Base::empty()) visit_empty(empty_id);
        return Base::empty();
    }
    void swap(Values& v) noexcept {
        Base::swap(v); ::std::swap(empty_id,v.empty_id);
    }
    template<class I> requires (!::std::is_convertible_v<I,Id>)
    Values(I first,I last,Location at=Location::current())
        : Base(first,last), site(at), empty_id(range_id(first,last)) {}
    template<class I> requires (!::std::is_convertible_v<I,Id>)
    void assign(I first,I last) {
        Base::assign(first,last); empty_id=range_id(first,last);
    }
    void assign(Id count,Element e) { Base::assign(count,e); empty_id=0; }
    void assign(::std::initializer_list<Element> entries) { *this=entries; }
    void clear() noexcept { Base::clear(); empty_id=0; }
    void resize(Id n,Element e={}) { if (n!=Base::size()) empty_id=0; Base::resize(n,e); }
    void pop_back() { Base::pop_back(); empty_id=0; }
    iterator erase(const_iterator pos) { empty_id=0; return {Base::erase(pos.it),0}; }
    iterator erase(const_iterator first,const_iterator last) {
        if (first!=last) empty_id=0;
        return {Base::erase(first.it,last.it),empty_id};
    }
    template<class I> iterator insert(const_iterator pos, I first, I last) {
        auto i=Base::insert(pos.it,first,last);
        empty_id=empty() ? range_id(first,last) : 0;
        return {i,empty_id};
    }
    iterator insert(const_iterator pos,Element v) { return {Base::insert(pos.it,v),0}; }
    iterator insert(const_iterator pos,Id n,Element v) { return {Base::insert(pos.it,n,v),0}; }
    iterator insert(const_iterator pos,::std::initializer_list<Element> v) { return {Base::insert(pos.it,v),0}; }
    iterator begin() noexcept { return {Base::begin(),empty_id,Base::empty() ? &empty_id : nullptr}; }
    iterator end() noexcept { return {Base::end(),empty_id,Base::empty() ? &empty_id : nullptr}; }
    const_iterator begin() const noexcept { return cbegin(); }
    const_iterator end() const noexcept { return cend(); }
    const_iterator cbegin() const noexcept { return {Base::cbegin(),empty_id}; }
    const_iterator cend() const noexcept { return {Base::cend(),empty_id}; }

    void stamp(Id id) {
        empty_id=Base::empty() ? id : 0;
        for (Id i=0;i<Base::size();++i) {
            (*this)[i].origin=id;
            (*this)[i].offset=i;
            (*this)[i].alternate=(*this)[i].value+1;
        }
    }
    Id receipt() const {
        if (Base::empty()) return empty_id;
        const Id id=front().origin;
        for (Id i=0;i<Base::size();++i) {
            const auto& e=(*this)[i];
            if (e.origin!=id || e.offset!=i || e.alternate!=e.value+1LL) return 0;
        }
        return id;
    }
};

// std::copy makes no assignment for an empty source. Bind that operation
// to the actual destination instead of accepting every empty container.
using ::std::copy;
template<class I> auto copy(Cursor<I> a, Cursor<I> b, Values::iterator dest) {
    auto result=::std::copy(a,b,dest);
    if (dest.empty_destination && a.empty_id && a.empty_id==b.empty_id && a==b)
        *dest.empty_destination=a.empty_id;
    return result;
}
template<class I> auto copy(Cursor<I> a, Cursor<I> b, ::std::back_insert_iterator<Values> dest) {
    using Output=::std::back_insert_iterator<Values>;
    struct Target : Output {
        explicit Target(Output it) : Output(it) {}
        Values& get() const { return *this->container; }
    };
    auto& target=Target(dest).get();
    if (target.empty() && a.empty_id && a.empty_id==b.empty_id && a==b)
        target.assign(a,b);
    return ::std::copy(a,b,dest);
}
)CPP";

// Rewrite type tokens only. This also covers aliases, helper parameters,
// temporaries and the trailing return types of the generated wrappers.
inline std::optional<std::string> instrument(std::string_view source, const std::string& scope,
        const std::vector<CppFunctionSignatureMatch>& functions, bool track_integers, bool track_vectors=true) {
    using namespace cpp_function_signature_detail;
    auto tokens=cpp_expression_repair_detail::tokens(source);
    if (!tokens) return {};
    std::erase_if(*tokens,[](const auto& t){return t.value.starts_with("comment:");});
    const auto& t=*tokens;
    std::string result;
    std::size_t pos=0;
    const auto modifier=[](std::string_view word) {
        return word=="id:unsigned" || word=="id:short" || word=="id:long" || word=="id:char";
    };
    // Only the client of the three operations (including its helpers) needs
    // scalar receipts. Keep the declared types, prototypes and computations
    // of the operations themselves intact. Their vectors are still observed.
    std::size_t depth=0, keep_int_until=0;
    for (std::size_t i=0;i<t.size();++i) {
        if (t[i].value=="op:{") ++depth;
        if (t[i].value=="op:}" && depth) --depth;
        if (!depth && i+1<t.size() && t[i+1].value=="op:(" && identifier(t[i].value)) {
            const auto name=std::string_view(t[i].value).substr(3);
            if (name=="main" || std::ranges::any_of(functions,[&](const auto& f){return name==f.name;})) {
                auto end=matching(t,i+1,t.size(),"op:(","op:)");
                while (end<t.size() && t[end].value!="op:{" && t[end].value!="op:;") ++end;
                if (end==t.size()) return {};
                if (name!="main" && t[end].value=="op:{") end=matching(t,end,t.size(),"op:{","op:}");
                keep_int_until=end;
            }
        }
        // Keep main's required return type and the other built-in integer
        // widths. A vector type is consumed as a whole before its inner int.
        if (track_integers && (t[i].value=="id:int" || t[i].value=="id:signed")) {
            auto last=i;
            if (i+1<t.size() && t[i].value!=t[i+1].value &&
                (t[i+1].value=="id:int" || t[i+1].value=="id:signed")) ++last;
            const auto before=i ? std::string_view(t[i-1].value) : std::string_view{};
            const auto after=last+1<t.size() ? std::string_view(t[last+1].value) : std::string_view{};
            const bool type_query=i>=2 && (t[i-2].value=="id:sizeof" ||
                t[i-2].value=="id:alignof" || t[i-2].value=="id:numeric_limits");
            // A leading return type occurs before the function name has
            // established keep_int_until. Preserve that part of the ABI too.
            const bool declared_return=!depth && identifier(after) &&
                std::ranges::any_of(functions,[&](const auto& fn){return after.substr(3)==fn.name;});
            if (i>=keep_int_until && !type_query && !modifier(before) && !modifier(after) &&
                    after!="id:main" && !declared_return) {
                result+=source.substr(pos,t[i].begin-pos);
                result+=" "+scope+"Element ";
                pos=t[last].end;
            }
            i=last;
            continue;
        }
        if (!track_vectors || i+3>=t.size()) continue;
        if (t[i].value=="id:std" && t[i+1].value=="op:::" && t[i+2].value=="id:copy" &&
                t[i+3].value=="op:(") {
            const auto first=i && t[i-1].value=="op:::" ? i-1 : i;
            result+=source.substr(pos,t[first].begin-pos);
            result+=" "+scope+"copy";
            pos=t[i+2].end;
            i+=2;
            continue;
        }
        if (t[i].value!="id:vector" || t[i+1].value!="op:<") continue;
        auto last=i+3;
        if (t[last].value!="op:>") ++last;
        if (last>=t.size() || !vector_type(views(t,i,last+1))) continue;
        auto first=i;
        if (first>=2 && t[first-1].value=="op:::" && t[first-2].value=="id:std") first-=2;
        if (first && t[first-1].value=="op:::") --first;
        result+=source.substr(pos,t[first].begin-pos);
        result+=" "+scope+"Values ";
        pos=t[last].end;
        i=last;
    }
    result+=source.substr(pos);
    return result;
}
} // namespace lgaed::curriculum::cpp_vector_origin
