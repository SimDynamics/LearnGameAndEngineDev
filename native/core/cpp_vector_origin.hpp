#pragma once

#include "core/cpp_function_signature_check.hpp"

namespace lgaed::curriculum::cpp_vector_origin {

// Only the private execution uses these types. The original translation unit
// and the isolated signature/behavior test both use the real std::vector<int>.
// A receipt belongs to a return event, never to an allocation or to the
// numerical contents of the vector. Copies of elements retain their position.
inline constexpr std::string_view observer = R"CPP(
using Id = ::std::size_t;
struct Element {
    int value{};
    Id origin{}, offset{};
    Element() = default;
    Element(int n) : value(n) {}
    operator int&() { return value; }
    operator const int&() const { return value; }
};

// Iterators carry the empty range's identity too. An empty vector copied
// using begin/end otherwise has no elements on which to carry the receipt.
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
    friend bool operator==(Cursor a,Cursor b) { return a.it==b.it; }
    friend auto operator<=>(Cursor a,Cursor b) { return a.it<=>b.it; }
};

class Values : public ::std::vector<Element> {
    using Base = ::std::vector<Element>;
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
    using Base::Base;
    Values() = default;
    Values(const Values&) = default;
    Values& operator=(const Values&) = default;
    Values(Values&& v) noexcept
        : Base(::std::move(v)), empty_id(::std::exchange(v.empty_id,0)) {}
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
    void swap(Values& v) noexcept {
        Base::swap(v); ::std::swap(empty_id,v.empty_id);
    }
    template<class I> requires (!::std::is_integral_v<I>)
    Values(I first,I last) : Base(first,last), empty_id(range_id(first,last)) {}
    template<class I> requires (!::std::is_integral_v<I>)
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
    iterator begin() noexcept { return {Base::begin(),empty_id,empty() ? &empty_id : nullptr}; }
    iterator end() noexcept { return {Base::end(),empty_id,empty() ? &empty_id : nullptr}; }
    const_iterator begin() const noexcept { return cbegin(); }
    const_iterator end() const noexcept { return cend(); }
    const_iterator cbegin() const noexcept { return {Base::cbegin(),empty_id}; }
    const_iterator cend() const noexcept { return {Base::cend(),empty_id}; }

    void stamp(Id id) {
        empty_id=empty() ? id : 0;
        for (Id i=0;i<Base::size();++i) {
            (*this)[i].origin=id;
            (*this)[i].offset=i;
        }
    }
    Id receipt() const {
        if (empty()) return empty_id;
        const Id id=front().origin;
        for (Id i=0;i<Base::size();++i)
            if ((*this)[i].origin!=id || (*this)[i].offset!=i) return 0;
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
inline std::optional<std::string> instrument(std::string_view source, const std::string& scope) {
    using namespace cpp_function_signature_detail;
    auto tokens=cpp_expression_repair_detail::tokens(source);
    if (!tokens) return {};
    std::erase_if(*tokens,[](const auto& t){return t.value.starts_with("comment:");});
    const auto& t=*tokens;
    std::string result;
    std::size_t pos=0;
    for (std::size_t i=0;i+3<t.size();++i) {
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
