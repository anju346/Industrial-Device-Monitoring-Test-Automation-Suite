#include "idms/ui/UiPostMessageBridge.h"

#include "idms/ui/Resource.h"

namespace idms {
namespace ui {

UiPostMessageBridge::UiPostMessageBridge(idms::domain::EventBus& eventBus)
    : eventBus_(eventBus),
      subscriptionId_(0U),
      targetHwnd_(nullptr) {}

UiPostMessageBridge::~UiPostMessageBridge() {
    Detach();
}

void UiPostMessageBridge::Attach(HWND targetHwnd) {
    Detach();
    if (targetHwnd == nullptr || !::IsWindow(targetHwnd)) {
        return;
    }
    targetHwnd_.store(targetHwnd, std::memory_order_release);
    subscriptionId_ = eventBus_.SubscribeAll(this);
}

void UiPostMessageBridge::Detach() {
    targetHwnd_.store(nullptr, std::memory_order_release);
    if (subscriptionId_ != 0U) {
        eventBus_.Unsubscribe(subscriptionId_);
        subscriptionId_ = 0U;
    }
}

void UiPostMessageBridge::OnEvent(const idms::domain::DomainEvent& event) {
    HWND hwnd = targetHwnd_.load(std::memory_order_acquire);
    if (hwnd == nullptr || !::IsWindow(hwnd)) {
        return;
    }

    // Heap-allocate copy; UI thread takes ownership via std::unique_ptr.
    auto* payload = new idms::domain::DomainEvent(event);
    const BOOL posted = ::PostMessageW(
        hwnd,
        WM_APP_DOMAIN_EVENT,
        static_cast<WPARAM>(event.type),
        reinterpret_cast<LPARAM>(payload));
    if (!posted) {
        delete payload;
    }
}

}  // namespace ui
}  // namespace idms
