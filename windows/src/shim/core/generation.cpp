#include "generation.hpp"

#include "logcat.hpp"
#include "reload.hpp"

EngineGeneration* EngineGeneration::instance() {
    static auto* const s_instance = new EngineGeneration;
    return s_instance;
}

void EngineGeneration::finish(QObject* root) {
    Reloadable::reloadRecursive(root, nullptr);
    singletonRegistry.onReload(nullptr);
    reloadComplete = true;
    emit reloadFinished();
    emit firePostReload();
}

namespace qs::log {

void initLogCategoryLevel(const char*, QtMsgType) {}

} // namespace qs::log
