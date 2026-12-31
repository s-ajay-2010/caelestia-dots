#pragma once

#include <qobject.h>
#include <type_traits>
#include <qqmlengine.h>

/// A read-only property that is set from C++ and announces its own changes.
#define QS_VALUE(type, name, initial)                                                                                  \
    Q_PROPERTY(type name READ name NOTIFY name##Changed)                                                               \
public:                                                                                                                \
    [[nodiscard]] type name() const { return m_##name; }                                                               \
    void update_##name(std::type_identity_t<type> value) {                                                                            \
        if (m_##name == value)                                                                                         \
            return;                                                                                                    \
        m_##name = value;                                                                                              \
        emit name##Changed();                                                                                          \
    }                                                                                                                  \
    Q_SIGNAL void name##Changed();                                                                                     \
                                                                                                                       \
private:                                                                                                               \
    type m_##name = initial;                                                                                           \
                                                                                                                       \
public:

namespace qs::service {

/// QML must not delete what a service hands out.
template <typename T> T* owned(T* object) {
    QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
    return object;
}

} // namespace qs::service
