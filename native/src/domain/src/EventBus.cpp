#include "idms/domain/DomainEvents.h"

#include <algorithm>
#include <exception>
#include <sstream>

namespace idms {
namespace domain {

EventBus::EventBus(idms::core::ILogger* logger)
    : nextId_(1U), logger_(logger) {}

EventBus::SubscriptionId EventBus::Subscribe(DomainEventType type, IEventObserver* observer) {
    if (observer == nullptr) {
        return 0U;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.id = nextId_++;
    entry.matchAll = false;
    entry.type = type;
    entry.observer = observer;
    subscribers_.push_back(entry);
    return entry.id;
}

EventBus::SubscriptionId EventBus::SubscribeAll(IEventObserver* observer) {
    if (observer == nullptr) {
        return 0U;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.id = nextId_++;
    entry.matchAll = true;
    entry.type = DomainEventType::TelemetryReceived;
    entry.observer = observer;
    subscribers_.push_back(entry);
    return entry.id;
}

EventBus::SubscriptionId EventBus::Subscribe(DomainEventType type,
                                             std::function<void(const DomainEvent&)> callback) {
    if (!callback) {
        return 0U;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.id = nextId_++;
    entry.matchAll = false;
    entry.type = type;
    entry.observer = nullptr;
    entry.callback = std::move(callback);
    subscribers_.push_back(entry);
    return entry.id;
}

void EventBus::Unsubscribe(SubscriptionId id) {
    if (id == 0U) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    subscribers_.erase(
        std::remove_if(subscribers_.begin(), subscribers_.end(),
                       [id](const Entry& e) { return e.id == id; }),
        subscribers_.end());
}

void EventBus::Publish(const DomainEvent& event) const {
    // Copy matching subscribers under lock, then invoke outside lock to avoid
    // deadlocks or lock-order inversions during re-entrant callbacks.
    std::vector<Entry> snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot.reserve(subscribers_.size());
        for (std::size_t i = 0U; i < subscribers_.size(); ++i) {
            const Entry& entry = subscribers_[i];
            if (entry.matchAll || entry.type == event.type) {
                snapshot.push_back(entry);
            }
        }
    }

    for (std::size_t i = 0U; i < snapshot.size(); ++i) {
        const Entry& entry = snapshot[i];
        try {
            if (entry.observer != nullptr) {
                entry.observer->OnEvent(event);
            } else if (entry.callback) {
                entry.callback(event);
            }
        } catch (const std::exception& ex) {
            if (logger_ != nullptr) {
                std::ostringstream oss;
                oss << "Observer #" << entry.id << " threw exception: " << ex.what();
                logger_->Log(idms::core::LogLevel::Error, "EventBus",
                             oss.str(), event.correlationId);
            }
        } catch (...) {
            if (logger_ != nullptr) {
                std::ostringstream oss;
                oss << "Observer #" << entry.id << " threw unknown exception.";
                logger_->Log(idms::core::LogLevel::Error, "EventBus",
                             oss.str(), event.correlationId);
            }
        }
    }
}

std::size_t EventBus::SubscriberCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return subscribers_.size();
}

}  // namespace domain
}  // namespace idms
