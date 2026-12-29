#ifndef IDMS_UI_POST_MESSAGE_BRIDGE_H_
#define IDMS_UI_POST_MESSAGE_BRIDGE_H_

#include <afxwin.h>

#include <atomic>

#include "idms/domain/DomainEvents.h"

namespace idms {
namespace ui {

// ---------------------------------------------------------------------------
// Thread-safe Observer -> MFC UI thread bridge.
// Allocates a shared_ptr<const DomainEvent> on the heap and posts it via
// Win32 ::PostMessage(WM_APP_DOMAIN_EVENT). If PostMessage fails (shutdown /
// queue full), memory is immediately reclaimed so zero leaks can occur.
// ---------------------------------------------------------------------------
class UiPostMessageBridge : public idms::domain::IEventObserver {
public:
    explicit UiPostMessageBridge(idms::domain::EventBus& eventBus);
    ~UiPostMessageBridge() override;

    void Attach(HWND targetHwnd);
    void Detach();

    void OnEvent(const idms::domain::DomainEvent& event) override;

private:
    idms::domain::EventBus& eventBus_;
    idms::domain::EventBus::SubscriptionId subscriptionId_;
    std::atomic<HWND> targetHwnd_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_POST_MESSAGE_BRIDGE_H_
