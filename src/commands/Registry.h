#pragma once

#include "commands/Transaction.h"
#include "commands/Values.h"
#include <functional>
#include <optional>
#include <tuple>

/** Everything that can be done to a project, declared once.

    A command is a struct with an id, one sentence of documentation, a working example,
    its arguments, and run(). Scripts, help, the interface and the tests all read the
    same declaration. See TrackCommands.h for examples. */
namespace daw::commands
{
template <class Owner, class T>
struct Arg
{
    std::string_view name;
    T Owner::* member;
    std::string_view doc;
    bool isOptional = false;
    Unit unit = Unit::none;
    double min = 0, max = 0;                    // equal when unlimited

    constexpr Arg optional() const              { auto a = *this; a.isOptional = true; return a; }

    constexpr Arg range (double low, double high, Unit u = Unit::none) const
    {
        auto a = *this;
        a.min = low; a.max = high; a.unit = u;
        return a;
    }
};

template <class Owner, class T>
constexpr Arg<Owner, T> arg (std::string_view name, T Owner::* member, std::string_view doc)     { return { name, member, doc }; }

struct ArgumentInfo
{
    std::string name, type, doc;
    bool isOptional = false, isList = false;
    Unit unit = Unit::none;
    double min = 0, max = 0;
};

using ArgumentList = std::vector<script::Argument>;

struct CommandInfo
{
    std::string id, doc, example;
    std::vector<ArgumentInfo> arguments;
    std::optional<Kind> result;                 // the kind of object it returns

    /** Reads the arguments without running anything. */
    std::function<Status (const ArgumentList&, const Scope&)> check;
    std::function<Result<std::optional<Ref>> (Transaction&, const ArgumentList&, const Scope&)> run;

    std::string signature() const;
};

/** How the text of a property relates to the engine parameter behind it. */
struct AutomationInfo
{
    std::function<te::AutomatableParameter* (const Project&, Ref)> parameter;       // null if this object has none
    std::function<std::string (const te::AutomatableParameter&, float)> print;
    std::function<Result<float> (const te::AutomatableParameter&, const std::string&)> read;
    bool isReversed = false;                            // the property falls while the parameter rises
};

/** A value on an object that can be read and assigned: t3.vol, pat2.len. */
struct PropertyInfo
{
    Kind kind = Kind::track;
    std::string name, doc;
    enum class Type { number, toggle, choice, text, object } type = Type::number;
    Unit unit = Unit::none;
    double min = 0, max = 0;

    /** Values are text at this level, printed so that setting what get returned changes nothing. */
    std::function<std::string (const Project&, Ref)> get;
    std::function<Status (Transaction&, Ref, const std::string&)> set;      // empty when read only
    std::vector<std::string> choices {};                                    // for choice
    std::optional<AutomationInfo> automation {};                            // empty when it can't be automated
};

class Registry
{
public:
    /** Every command and property in the application. */
    static const Registry& get();

    const std::vector<CommandInfo>& commands() const            { return commandList; }
    const std::vector<PropertyInfo>& properties() const         { return propertyList; }
    const CommandInfo* findCommand (std::string_view id) const;

    /** Properties that every object of a kind has. Devices have more: see Properties.h. */
    const PropertyInfo* findProperty (Kind, std::string_view name) const;

    template <class Command> void add();
    void add (PropertyInfo);

private:
    std::vector<CommandInfo> commandList;
    std::vector<PropertyInfo> propertyList;
};

//==============================================================================
namespace detail
{
/** The argument at this position in the declaration, given by name or by place. */
const script::Expression* findArgument (const ArgumentList&, std::string_view name, std::size_t place);
Status checkNames (const ArgumentList&, const std::vector<ArgumentInfo>&);
Status checkRange (double value, double min, double max, Unit);

template <class T> struct RemoveOptional                    { using Type = T; static constexpr bool isOptional = false; };
template <class T> struct RemoveOptional<std::optional<T>>  { using Type = T; static constexpr bool isOptional = true; };

template <class Owner, class T>
Status readArgument (Owner& target, const Arg<Owner, T>& a, std::size_t place, const ArgumentList& given, const Scope& scope)
{
    using Value = typename RemoveOptional<T>::Type;
    const auto* expression = findArgument (given, a.name, place);

    if (expression == nullptr)
    {
        if (a.isOptional || RemoveOptional<T>::isOptional) return Ok {};
        return Error { "needs " + std::string (a.name) + ": " + std::string (a.doc) };
    }

    auto value = ValueType<Value>::read (*expression, scope, a.unit);
    if (! value) return Error { std::string (a.name) + ": " + value.error().message };

    if constexpr (std::is_arithmetic_v<Value>)
        if (auto status = checkRange ((double) *value, a.min, a.max, a.unit); ! status)
            return Error { std::string (a.name) + ": " + status.error().message };

    target.*(a.member) = std::move (*value);
    return Ok {};
}

template <class Command>
Result<typename Command::Args> readArguments (const ArgumentList& given, const Scope& scope, const std::vector<ArgumentInfo>& infos)
{
    if (auto status = checkNames (given, infos); ! status) return status.error();

    typename Command::Args args {};
    Status status = Ok {};
    std::size_t place = 0;

    std::apply ([&] (const auto&... a) { ((status && (status = readArgument (args, a, place++, given, scope), true)), ...); }, Command::args);

    if (! status) return status.error();
    return args;
}

template <class Command>
std::vector<ArgumentInfo> describeArguments()
{
    std::vector<ArgumentInfo> infos;

    const auto describe = [&]<class O, class T> (const Arg<O, T>& a)
    {
        using Value = typename RemoveOptional<T>::Type;
        infos.push_back ({ std::string (a.name), std::string (ValueType<Value>::name), std::string (a.doc),
                           a.isOptional || RemoveOptional<T>::isOptional, IsList<Value>::value, a.unit, a.min, a.max });
    };

    std::apply ([&] (const auto&... a) { (describe (a), ...); }, Command::args);
    return infos;
}
}

template <class Command>
void Registry::add()
{
    using Out = typename Command::Out;
    CommandInfo info;
    info.id = Command::id;
    info.doc = Command::doc;
    info.example = Command::example;
    info.arguments = detail::describeArguments<Command>();
    if constexpr (! std::is_same_v<Out, Ok>) info.result = Out::kind;

    info.check = [infos = info.arguments] (const ArgumentList& given, const Scope& scope) -> Status
    {
        const auto args = detail::readArguments<Command> (given, scope, infos);
        if (! args) return args.error();
        return Ok {};
    };

    info.run = [infos = info.arguments] (Transaction& t, const ArgumentList& given, const Scope& scope) -> Result<std::optional<Ref>>
    {
        const auto args = detail::readArguments<Command> (given, scope, infos);
        if (! args) return args.error();
        auto result = Command::run (t, *args);
        if (! result) return result.error();
        if constexpr (std::is_same_v<Out, Ok>) return std::optional<Ref> {};
        else                                   return std::optional<Ref> { Ref (*result) };
    };

    commandList.push_back (std::move (info));
}
}
