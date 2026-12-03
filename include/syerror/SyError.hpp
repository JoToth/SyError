#pragma once

#include <algorithm>
#include <concepts>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace syerror {

// Legacy-side specialization point. The library never supplies a default mapping:
// Converter<ErrorObj<Details, OptIn>, Legacy>::convert(const ErrorObj<...>&).
template<class Source, class Target>
struct Converter;

namespace detail {
template<class Source, class Target>
concept HasConverter = requires(const Source& source) {
    { Converter<Source, Target>::convert(source) } -> std::same_as<Target>;
};
} // namespace detail

// Explicit legacy conversion is available for either AllowImplicitConversion value.
// A legacy integration supplies the Converter specialization, not SyError.
template<class Target, class Source>
    requires detail::HasConverter<Source, Target>
[[nodiscard]] Target convert(const Source& source) {
    return Converter<Source, Target>::convert(source);
}

class IError {
public:
    virtual ~IError() = default;
    [[nodiscard]] virtual std::unique_ptr<IError> clone() const = 0;
};

template<class T>
concept IClonable = requires(const T& value) {
    { value.clone() } -> std::same_as<std::unique_ptr<T>>;
};

class ErrorHandlerDelegate {
public:
    virtual ~ErrorHandlerDelegate() = default;
    virtual void invoke(IError& error) = 0;

    // Preserve existing reference-only delegates. Null is a no-op.
    virtual void invoke(IError* error) {
        if (error) invoke(*error);
    }
};

template<class Error>
class TypedErrorHandlerDelegate : public ErrorHandlerDelegate {
public:
    void invoke(IError& error) override { dispatchTyped(&error); }

    void invoke(IError* error) override {
        // Forward valid pointers through the virtual reference entry point:
        // derived classes that override invoke(IError&) remain respected.
        if (error) invoke(*error);
        else dispatchTyped(error);
    }

    [[nodiscard]] virtual bool canApply(const Error&) const { return true; }
    virtual void callback(Error&) = 0;

private:
    void dispatchTyped(IError* error) {
        if (auto* typed = dynamic_cast<Error*>(error); typed && canApply(*typed)) {
            callback(*typed);
        }
    }
};

class DelegateList {
public:
    using Handler = std::shared_ptr<ErrorHandlerDelegate>;

    [[nodiscard]] bool add(const Handler& handler) {
        if (!handler) return false;
        std::lock_guard lock(mutex_);
        if (contains(handler)) return false;
        handlers_.push_back(handler);
        return true;
    }

    [[nodiscard]] bool remove(const Handler& handler) {
        if (!handler) return false;
        std::lock_guard lock(mutex_);
        return eraseExistingNoexcept(handler);
    }

    [[nodiscard]] std::vector<Handler> snapshot() const {
        std::lock_guard lock(mutex_);
        return handlers_;
    }

private:
    // shared_ptr moves/destruction, pointer comparison, and vector iteration
    // cannot throw. The potentially throwing mutex lock stays in remove().
    [[nodiscard]] bool eraseExistingNoexcept(const Handler& handler) noexcept {
        const auto it = std::find_if(handlers_.begin(), handlers_.end(),
                                     [&](const auto& current) { return current.get() == handler.get(); });
        if (it == handlers_.end()) return false;
        handlers_.erase(it);
        return true;
    }

    [[nodiscard]] bool contains(const Handler& handler) const noexcept {
        return std::any_of(handlers_.begin(), handlers_.end(),
                           [&](const auto& current) { return current.get() == handler.get(); });
    }

    mutable std::mutex mutex_;
    std::vector<Handler> handlers_;
};

namespace detail {
// Owner identity plus object address handles aliasing shared_ptr and avoids address reuse/ABA.
// Weak keys never retain the delegate, and their retained control blocks prevent ABA reuse.
class Exclusions {
public:
    using Handler = DelegateList::Handler;

    [[nodiscard]] bool exclude(const Handler& handler) {
        if (!handler) return false;
        return entries_[std::weak_ptr<ErrorHandlerDelegate>{handler}].insert(handler.get()).second;
    }

    [[nodiscard]] bool include(const Handler& handler) noexcept {
        if (!handler) return false;
        const auto it = entries_.find(handler);
        if (it == entries_.end()) return false;
        const bool changed = it->second.erase(handler.get()) != 0;
        if (it->second.empty()) entries_.erase(it);
        return changed;
    }

    [[nodiscard]] bool contains(const Handler& handler) const noexcept {
        const auto it = entries_.find(handler);
        return it != entries_.end() && it->second.contains(handler.get());
    }

private:
    std::map<std::weak_ptr<ErrorHandlerDelegate>,
             std::unordered_set<ErrorHandlerDelegate*>,
             std::owner_less<>> entries_;
};

template<class T>
concept HasDelegates = requires {
    { T::getDelegates() } -> std::same_as<DelegateList&>;
};
} // namespace detail

template<class Type, bool AllowImplicitConversion = false>
class ErrorObj : public IError {
public:
    using details_type = Type;

private:
    std::unique_ptr<Type> owned_;

public:
    Type& details;

private:
    detail::Exclusions exclusions_;

    struct CopyState {
        std::unique_ptr<Type> owned;
        Type* referent;
    };

    [[nodiscard]] static CopyState copyState(const Type& source) {
        if constexpr (IClonable<Type>) {
            auto copy = source.clone();
            // A custom clone may return nullptr; retain the existing borrowed fallback.
            Type* referent = copy ? copy.get() : const_cast<Type*>(&source);
            return {std::move(copy), referent};
        } else if constexpr (std::copy_constructible<Type>) {
            auto copy = std::make_unique<Type>(source);
            Type* referent = copy.get();
            return {std::move(copy), referent};
        } else {
            return {nullptr, const_cast<Type*>(&source)};
        }
    }

    explicit ErrorObj(CopyState state, detail::Exclusions exclusions)
        : owned_(std::move(state.owned)), details(*state.referent),
          exclusions_(std::move(exclusions)) {}

public:
    ErrorObj() requires std::default_initializable<Type>
        : owned_(std::make_unique<Type>()), details(*owned_) {}

    // Borrowing an lvalue never transfers its ownership.
    explicit ErrorObj(Type& source) noexcept : details(source) {}
    explicit ErrorObj(std::reference_wrapper<Type> source) noexcept : details(source.get()) {}

    // A const lvalue is always copied, never borrowed.
    explicit ErrorObj(const Type& source) requires std::copy_constructible<Type>
        : owned_(std::make_unique<Type>(source)), details(*owned_) {}

    template<class... Args>
        requires (sizeof...(Args) > 0 && std::constructible_from<Type, Args...> &&
                  !(sizeof...(Args) == 1 &&
                    (std::same_as<std::remove_cvref_t<Args>, std::reference_wrapper<Type>> && ...)))
    explicit ErrorObj(Args&&... args)
        : owned_(std::make_unique<Type>(std::forward<Args>(args)...)), details(*owned_) {}

    ErrorObj(const ErrorObj& other)
        : ErrorObj(copyState(other.details), other.exclusions_) {}

    ErrorObj(ErrorObj&& other) noexcept
        : owned_(std::move(other.owned_)), details(other.details),
          exclusions_(std::move(other.exclusions_)) {}

    // Only the opt-in spelling enables implicit conversion. The converter
    // receives the entire ErrorObj, including its type-specific behavior.
    template<class Target>
        requires (AllowImplicitConversion && detail::HasConverter<ErrorObj, Target>)
    operator Target() const {
        return Converter<ErrorObj, Target>::convert(*this);
    }

    ErrorObj& operator=(const ErrorObj&) = delete;
    ErrorObj& operator=(ErrorObj&&) = delete;

    [[nodiscard]] std::unique_ptr<IError> clone() const override {
        return std::make_unique<ErrorObj>(*this);
    }

    [[nodiscard]] bool excludeDelegate(const DelegateList::Handler& handler) {
        return exclusions_.exclude(handler);
    }
    [[nodiscard]] bool includeDelegate(const DelegateList::Handler& handler) {
        return exclusions_.include(handler);
    }

    void invokeDelegates() {
        static_assert(detail::HasDelegates<Type>,
                      "Type must expose static DelegateList& getDelegates() to invoke delegates");
        if constexpr (detail::HasDelegates<Type>) {
            for (const auto& handler : Type::getDelegates().snapshot()) {
                if (!exclusions_.contains(handler)) handler->invoke(*this);
            }
        }
    }
};

} // namespace syerror
