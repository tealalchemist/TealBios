// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/utility.hpp>

template<typename T, typename E>
class Result
{
public:
    static constexpr Result Success(const T& value);
    static constexpr Result Success(T&& value);
    static constexpr Result Failure(const E& error);
    static constexpr Result Failure(E&& error);

    constexpr Result(const Result& other);
    constexpr Result(Result&& other);
    constexpr ~Result();

    constexpr Result& operator=(const Result& other);
    constexpr Result& operator=(Result&& other);

    [[nodiscard]] constexpr bool HasValue() const noexcept;
    [[nodiscard]] constexpr explicit operator bool() const noexcept;

    [[nodiscard]] constexpr T& Value();
    [[nodiscard]] constexpr const T& Value() const;
    [[nodiscard]] constexpr E& Error();
    [[nodiscard]] constexpr const E& Error() const;

    [[nodiscard]] constexpr T& operator*();
    [[nodiscard]] constexpr const T& operator*() const;
    [[nodiscard]] constexpr T* operator->();
    [[nodiscard]] constexpr const T* operator->() const;

private:
    struct SuccessTag
    {
    };
    struct FailureTag
    {
    };

    constexpr Result(SuccessTag, const T& value);
    constexpr Result(SuccessTag, T&& value);
    constexpr Result(FailureTag, const E& error);
    constexpr Result(FailureTag, E&& error);

    constexpr void Destroy() noexcept;

    union Storage
    {
        constexpr Storage() noexcept;
        constexpr ~Storage();

        char m_empty;
        T m_value;
        E m_error;
    } m_storage;

    bool m_hasValue;
};

template<typename T, typename E>
constexpr Result<T, E> Result<T, E>::Success(const T& value)
{
    return Result{SuccessTag{}, value};
}

template<typename T, typename E>
constexpr Result<T, E> Result<T, E>::Success(T&& value)
{
    return Result{SuccessTag{}, Move(value)};
}

template<typename T, typename E>
constexpr Result<T, E> Result<T, E>::Failure(const E& error)
{
    return Result{FailureTag{}, error};
}

template<typename T, typename E>
constexpr Result<T, E> Result<T, E>::Failure(E&& error)
{
    return Result{FailureTag{}, Move(error)};
}

template<typename T, typename E>
constexpr Result<T, E>::Result(const Result& other)
  : m_hasValue{other.m_hasValue}
{
    if (m_hasValue)
    {
        ConstructAt(&m_storage.m_value, other.m_storage.m_value);
    }
    else
    {
        ConstructAt(&m_storage.m_error, other.m_storage.m_error);
    }
}

template<typename T, typename E>
constexpr Result<T, E>::Result(Result&& other)
  : m_hasValue{other.m_hasValue}
{
    if (m_hasValue)
    {
        ConstructAt(&m_storage.m_value, Move(other.m_storage.m_value));
    }
    else
    {
        ConstructAt(&m_storage.m_error, Move(other.m_storage.m_error));
    }
}

template<typename T, typename E>
constexpr Result<T, E>::~Result()
{
    Destroy();
}

template<typename T, typename E>
constexpr Result<T, E>& Result<T, E>::operator=(const Result& other)
{
    if (this == &other)
    {
        return *this;
    }

    Destroy();
    m_hasValue = other.m_hasValue;

    if (m_hasValue)
    {
        ConstructAt(&m_storage.m_value, other.m_storage.m_value);
    }
    else
    {
        ConstructAt(&m_storage.m_error, other.m_storage.m_error);
    }

    return *this;
}

template<typename T, typename E>
constexpr Result<T, E>& Result<T, E>::operator=(Result&& other)
{
    if (this == &other)
    {
        return *this;
    }

    Destroy();
    m_hasValue = other.m_hasValue;

    if (m_hasValue)
    {
        ConstructAt(&m_storage.m_value, Move(other.m_storage.m_value));
    }
    else
    {
        ConstructAt(&m_storage.m_error, Move(other.m_storage.m_error));
    }

    return *this;
}

template<typename T, typename E>
constexpr bool Result<T, E>::HasValue() const noexcept
{
    return m_hasValue;
}

template<typename T, typename E>
constexpr Result<T, E>::operator bool() const noexcept
{
    return m_hasValue;
}

template<typename T, typename E>
constexpr T& Result<T, E>::Value()
{
    if (!m_hasValue)
    {
        panic("Result contains an error");
    }

    return m_storage.m_value;
}

template<typename T, typename E>
constexpr const T& Result<T, E>::Value() const
{
    if (!m_hasValue)
    {
        panic("Result contains an error");
    }

    return m_storage.m_value;
}

template<typename T, typename E>
constexpr E& Result<T, E>::Error()
{
    if (m_hasValue)
    {
        panic("Result contains a value");
    }

    return m_storage.m_error;
}

template<typename T, typename E>
constexpr const E& Result<T, E>::Error() const
{
    if (m_hasValue)
    {
        panic("Result contains a value");
    }

    return m_storage.m_error;
}

template<typename T, typename E>
constexpr T& Result<T, E>::operator*()
{
    return Value();
}

template<typename T, typename E>
constexpr const T& Result<T, E>::operator*() const
{
    return Value();
}

template<typename T, typename E>
constexpr T* Result<T, E>::operator->()
{
    return &Value();
}

template<typename T, typename E>
constexpr const T* Result<T, E>::operator->() const
{
    return &Value();
}

template<typename T, typename E>
constexpr Result<T, E>::Result(SuccessTag, const T& value)
  : m_hasValue{true}
{
    ConstructAt(&m_storage.m_value, value);
}

template<typename T, typename E>
constexpr Result<T, E>::Result(SuccessTag, T&& value)
  : m_hasValue{true}
{
    ConstructAt(&m_storage.m_value, Move(value));
}

template<typename T, typename E>
constexpr Result<T, E>::Result(FailureTag, const E& error)
  : m_hasValue{false}
{
    ConstructAt(&m_storage.m_error, error);
}

template<typename T, typename E>
constexpr Result<T, E>::Result(FailureTag, E&& error)
  : m_hasValue{false}
{
    ConstructAt(&m_storage.m_error, Move(error));
}

template<typename T, typename E>
constexpr void Result<T, E>::Destroy() noexcept
{
    if (m_hasValue)
    {
        DestroyAt(&m_storage.m_value);
    }
    else
    {
        DestroyAt(&m_storage.m_error);
    }
}

template<typename T, typename E>
constexpr Result<T, E>::Storage::Storage() noexcept
  : m_empty{}
{
}

template<typename T, typename E>
constexpr Result<T, E>::Storage::~Storage()
{
}

template<typename E>
class Result<void, E>
{
public:
    static constexpr Result Success();
    static constexpr Result Failure(const E& error);
    static constexpr Result Failure(E&& error);

    constexpr Result(const Result& other);
    constexpr Result(Result&& other);
    constexpr ~Result();

    constexpr Result& operator=(const Result& other);
    constexpr Result& operator=(Result&& other);

    [[nodiscard]] constexpr bool HasValue() const noexcept;
    [[nodiscard]] constexpr explicit operator bool() const noexcept;

    constexpr void Value() const;
    [[nodiscard]] constexpr E& Error();
    [[nodiscard]] constexpr const E& Error() const;

private:
    struct SuccessTag
    {
    };
    struct FailureTag
    {
    };

    constexpr explicit Result(SuccessTag);
    constexpr Result(FailureTag, const E& error);
    constexpr Result(FailureTag, E&& error);

    constexpr void Destroy() noexcept;

    union Storage
    {
        constexpr Storage() noexcept;
        constexpr ~Storage();

        char m_empty;
        E m_error;
    } m_storage;

    bool m_hasValue;
};

template<typename E>
constexpr Result<void, E> Result<void, E>::Success()
{
    return Result{SuccessTag{}};
}

template<typename E>
constexpr Result<void, E> Result<void, E>::Failure(const E& error)
{
    return Result{FailureTag{}, error};
}

template<typename E>
constexpr Result<void, E> Result<void, E>::Failure(E&& error)
{
    return Result{FailureTag{}, Move(error)};
}

template<typename E>
constexpr Result<void, E>::Result(const Result& other)
  : m_hasValue{other.m_hasValue}
{
    if (!m_hasValue)
    {
        ConstructAt(&m_storage.m_error, other.m_storage.m_error);
    }
}

template<typename E>
constexpr Result<void, E>::Result(Result&& other)
  : m_hasValue{other.m_hasValue}
{
    if (!m_hasValue)
    {
        ConstructAt(&m_storage.m_error, Move(other.m_storage.m_error));
    }
}

template<typename E>
constexpr Result<void, E>::~Result()
{
    Destroy();
}

template<typename E>
constexpr Result<void, E>& Result<void, E>::operator=(const Result& other)
{
    if (this == &other)
    {
        return *this;
    }

    Destroy();
    m_hasValue = other.m_hasValue;

    if (!m_hasValue)
    {
        ConstructAt(&m_storage.m_error, other.m_storage.m_error);
    }

    return *this;
}

template<typename E>
constexpr Result<void, E>& Result<void, E>::operator=(Result&& other)
{
    if (this == &other)
    {
        return *this;
    }

    Destroy();
    m_hasValue = other.m_hasValue;

    if (!m_hasValue)
    {
        ConstructAt(&m_storage.m_error, Move(other.m_storage.m_error));
    }

    return *this;
}

template<typename E>
constexpr bool Result<void, E>::HasValue() const noexcept
{
    return m_hasValue;
}

template<typename E>
constexpr Result<void, E>::operator bool() const noexcept
{
    return m_hasValue;
}

template<typename E>
constexpr void Result<void, E>::Value() const
{
    if (!m_hasValue)
    {
        panic("Result contains an error");
    }
}

template<typename E>
constexpr E& Result<void, E>::Error()
{
    if (m_hasValue)
    {
        panic("Result contains a value");
    }

    return m_storage.m_error;
}

template<typename E>
constexpr const E& Result<void, E>::Error() const
{
    if (m_hasValue)
    {
        panic("Result contains a value");
    }

    return m_storage.m_error;
}

template<typename E>
constexpr Result<void, E>::Result(SuccessTag)
  : m_hasValue{true}
{
}

template<typename E>
constexpr Result<void, E>::Result(FailureTag, const E& error)
  : m_hasValue{false}
{
    ConstructAt(&m_storage.m_error, error);
}

template<typename E>
constexpr Result<void, E>::Result(FailureTag, E&& error)
  : m_hasValue{false}
{
    ConstructAt(&m_storage.m_error, Move(error));
}

template<typename E>
constexpr void Result<void, E>::Destroy() noexcept
{
    if (!m_hasValue)
    {
        DestroyAt(&m_storage.m_error);
    }
}

template<typename E>
constexpr Result<void, E>::Storage::Storage() noexcept
  : m_empty{}
{
}

template<typename E>
constexpr Result<void, E>::Storage::~Storage()
{
}
