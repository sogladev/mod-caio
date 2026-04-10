#ifndef SMALLFOLK_H
#define SMALLFOLK_H

#include <array>
#include <concepts>
#include <cstddef> // size_t
#include <deque>
#include <forward_list>
#include <list>
#include <map>
#include <memory>    // std::unique_ptr
#include <stdexcept> // std::logic_error
#include <string>
#include <unordered_map>
#include <utility>
#include <utility> // std::move
#include <vector>
#include <type_traits>

class smallfolk_exception : public std::logic_error
{
public:
    static size_t const size = 2048;

    explicit smallfolk_exception(char const* format, ...);
    [[nodiscard]] char const* what() const noexcept override;

    std::string errmsg;
};

enum LuaTypeTag
{
    TNIL,
    TSTRING,
    TNUMBER,
    TTABLE,
    TBOOL,
};

class LuaVal;
size_t LuaValHash(LuaVal const& v);

namespace std
{
    template <> struct hash<LuaVal>
    {
    public:
        size_t operator()(LuaVal const& v) const
        {
            return LuaValHash(v);
        };
    };
} // namespace std

class LuaVal
{
public:
    // static nil value, same as LuaVal(TNIL);
    // You can use it as for example as default const reference
    static LuaVal const nil;

    // returns the string representation of the value info similar to lua tostring
    [[nodiscard]] std::string tostring() const;

    // use as the hasher for containers, for example std::unordered_map<LuaVal, int, LuaVal::LuaValHasher>
    struct LuaValHasher
    {
        size_t operator()(LuaVal const& v) const;
    };

    typedef std::unordered_map<LuaVal, LuaVal> LuaTable;
    typedef std::unique_ptr<LuaTable> TblPtr; // circular reference memleak if insert self to self

    explicit LuaVal(LuaTypeTag const tag) : tag(tag), tbl_ptr(tag == TTABLE ? new LuaTable() : nullptr), d(0), b(false) { }

    LuaVal() : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false) { }

    explicit LuaVal(int const d) : tag(TNUMBER), tbl_ptr(nullptr), d(d), b(false) { }

    explicit LuaVal(unsigned int const d) : tag(TNUMBER), tbl_ptr(nullptr), d(d), b(false) { }

    explicit LuaVal(double const d) : tag(TNUMBER), tbl_ptr(nullptr), d(d), b(false) { }

    explicit LuaVal(std::string s) : tag(TSTRING), tbl_ptr(nullptr), s(std::move(s)), d(0), b(false) { }

    explicit LuaVal(char const* s) : tag(TSTRING), tbl_ptr(nullptr), s(s), d(0), b(false) { }

    explicit LuaVal(bool const b) : tag(TBOOL), tbl_ptr(nullptr), d(0), b(b) { }

    LuaVal(LuaVal const& val) :
        tag(val.tag),
        tbl_ptr(val.tag == TTABLE ? val.tbl_ptr ? new LuaTable(*val.tbl_ptr) : new LuaTable() : nullptr),
        s(val.s),
        d(val.d),
        b(val.b)
    { }

    LuaVal(LuaVal&& val) noexcept :
        tag(val.tag),
        tbl_ptr(std::move(val.tbl_ptr)),
        s(std::move(val.s)),
        d(val.d),
        b(val.b)
    { }

    LuaVal(std::initializer_list<LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T> LuaVal(std::initializer_list<T> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    explicit LuaVal(std::vector<LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T> explicit LuaVal(std::vector<T> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    explicit LuaVal(std::list<LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T> explicit LuaVal(std::list<T> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <size_t C> explicit LuaVal(std::array<LuaVal, C> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T, size_t C> explicit LuaVal(std::array<T, C> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    explicit LuaVal(std::deque<LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T> explicit LuaVal(std::deque<T> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    explicit LuaVal(std::forward_list<LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    template <typename T> explicit LuaVal(std::forward_list<T> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeSequence(l);
    }

    explicit LuaVal(std::map<LuaVal, LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeMap(l);
    }

    template <typename K, typename V> explicit LuaVal(std::map<K, V> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeMap(l);
    }

    explicit LuaVal(std::unordered_map<LuaVal, LuaVal> const& l) : tag(TTABLE), tbl_ptr(new LuaTable(l)), d(0), b(false) { }

    template <typename K, typename V>
    explicit LuaVal(std::unordered_map<K, V> const& l) : tag(TTABLE), tbl_ptr(new LuaTable()), d(0), b(false)
    {
        InitializeMap(l);
    }

    static LuaVal table()
    {
        return LuaVal(TTABLE);
    }

    template <std::integral T>
        requires(!std::same_as<std::remove_cvref_t<T>, bool>)
    static LuaVal number(T value)
    {
        return LuaVal(static_cast<double>(value));
    }

    template <std::floating_point T>
    static LuaVal number(T value)
    {
        return LuaVal(static_cast<double>(value));
    }

    static LuaVal boolean(bool value)
    {
        return LuaVal(value);
    }

    static LuaVal string(std::string value)
    {
        return LuaVal(std::move(value));
    }

    static LuaVal string(char const* value)
    {
        return LuaVal(value);
    }

    static LuaVal mrg(LuaVal const& l, LuaVal const& r)
    {
        LuaVal t = l;
        for (auto const& v : r.tbl())
            t[v.first] = v.second;
        return t;
    }

    static LuaVal mrg(LuaVal&& l, LuaVal&& r)
    {
        return mrg(l, std::move(r));
    }

    static LuaVal mrg(LuaVal&& l, LuaVal const& r)
    {
        for (auto const& v : r.tbl())
            l[v.first] = v.second;
        return std::move(l);
    }

    static LuaVal mrg(LuaVal const& l, LuaVal&& r)
    {
        for (auto const& v : l.tbl())
            r.setignore(v.first, v.second);
        return std::move(r);
    }

    ~LuaVal() = default;

    [[nodiscard]] bool isstring() const
    {
        return tag == TSTRING;
    }

    [[nodiscard]] bool isnumber() const
    {
        return tag == TNUMBER;
    }

    [[nodiscard]] bool istable() const
    {
        return tag == TTABLE;
    }

    [[nodiscard]] bool isbool() const
    {
        return tag == TBOOL;
    }

    [[nodiscard]] bool isnil() const
    {
        return tag == TNIL;
    }

    // gettable, adds key-nil pair if not existing
    // nil key throws error
    LuaVal& operator[](LuaVal const& k);
    LuaVal const& operator[](LuaVal const& k) const;
    // gettable
    [[nodiscard]] LuaVal const& get(LuaVal const& k) const;
    // returns true if value was found with key
    [[nodiscard]] bool has(LuaVal const& k) const;
    // settable, return self
    LuaVal& set(LuaVal const& k, LuaVal const& v);
    // settable ignore if exists, return self
    LuaVal& setignore(LuaVal const& k, LuaVal const& v);
    // erase, return self
    LuaVal& rem(LuaVal const& k);
    // table array size, not actual element count
    [[nodiscard]] unsigned int len() const;
    // table.insert, return self
    LuaVal& insert(LuaVal const& v, LuaVal const& pos = nil);
    // table.remove, return self
    LuaVal& remove(LuaVal const& pos = nil);

    // get a number value
    [[nodiscard]] double num() const
    {
        if (!isnumber())
            throw smallfolk_exception("using num on non number object");
        return d;
    }

    // get a boolean value
    [[nodiscard]] bool boolean() const
    {
        if (!isbool())
            throw smallfolk_exception("using boolean on non bool object");
        return b;
    }

    // get a string value
    [[nodiscard]] std::string const& str() const
    {
        if (!isstring())
            throw smallfolk_exception("using str on non string object");
        return s;
    }

    // get a table value
    [[nodiscard]] LuaTable const& tbl() const
    {
        if (!istable())
            throw smallfolk_exception("using tbl on non table object");
        return *tbl_ptr;
    }

    // Returns a typetag, the internal identifier for each type
    [[nodiscard]] LuaTypeTag typetag() const
    {
        return tag;
    }

    // Returns the LuaVal's type as a string
    [[nodiscard]] std::string type() const
    {
        return type(typetag());
    }

    // Returns the type tag's type as a string
    static std::string type(LuaTypeTag tag);

    // serializes the value into string
    // errmsg is optional value to output error message to on failure
    // returns empty string on error
    std::string dumps(std::string* errmsg = nullptr) const;

    // deserialize a string into a LuaVal
    // string param is deserialized string
    // errmsg is optional value to output error message to on failure
    static LuaVal loads(std::string const& string, std::string* errmsg = nullptr);

    bool operator==(LuaVal const& rhs) const;

    bool operator!=(LuaVal const& rhs) const
    {
        return !(*this == rhs);
    }

    // You can use !val to check for nil or false
    explicit operator bool() const;

    LuaVal& operator=(LuaVal const& val);

    LuaVal& operator=(LuaVal&& val) noexcept
    {
        tag = val.tag;
        tbl_ptr = std::move(val.tbl_ptr);
        s = std::move(val.s);
        d = val.d;
        b = val.b;
        return *this;
    }

private:
    template <typename T> void InitializeSequence(T const& l)
    {
        LuaTable& tbl = *tbl_ptr;
        unsigned int i = 0;
        for (auto const& v : l)
        {
            LuaVal vv(v);
            if (vv.isnil())
                ++i;
            else
                tbl[LuaVal(++i)] = std::move(vv);
        }
    }

    template <typename T> void InitializeMap(T const& l)
    {
        LuaTable& tbl = *tbl_ptr;
        for (auto const& e : l)
        {
            LuaVal k(e.first);
            LuaVal v(e.second);
            if (!k.isnil() && !v.isnil())
                tbl[std::move(k)] = std::move(v);
        }
    }

    friend size_t LuaValHash(LuaVal const& v);

    LuaTypeTag tag;
    TblPtr tbl_ptr;
    std::string s;
    // int64_t i; // lua 5.3 support?
    double d;
    bool b;
};

#endif
