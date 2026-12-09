#pragma once

#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <utility>

namespace vi_stance {

template<class Command>
struct SelectedCommand {
    Command command;
    std::uint64_t generation;
};

// The script thread publishes selection changes; the UI thread stamps actions
// without reading the script thread's identity/handle/pending-profile objects.
class SelectionEpoch {
public:
    void advance() noexcept { generation_.fetch_add(1, std::memory_order_acq_rel); }

    template<class Command>
    SelectedCommand<Command> stamp(Command command) const noexcept {
        return {command, generation_.load(std::memory_order_acquire)};
    }

    template<class Command>
    bool accepts(const SelectedCommand<Command>& command) const noexcept {
        return command.generation == generation_.load(std::memory_order_acquire);
    }

private:
    std::atomic<std::uint64_t> generation_{0};
};

enum class CommandDisposition { Completed, Stale, Failed };

// Command failures are deliberately not observation failures: this boundary
// neither clears a valid car selection nor changes the prepared profile.
// Actions that read data should assign their new value only after success.
template<class Command, class Action, class OnError>
CommandDisposition execute_selected(const SelectionEpoch& epoch,
                                    const SelectedCommand<Command>& command,
                                    Action&& action, OnError&& on_error) {
    if (!epoch.accepts(command)) return CommandDisposition::Stale;
    const auto report = [&](const char* text) noexcept {
        try { std::invoke(on_error, text); } catch (...) {}
    };
    try {
        std::invoke(std::forward<Action>(action), command.command);
        return CommandDisposition::Completed;
    } catch (const std::exception& error) {
        report(error.what());
    } catch (...) {
        report("Unknown command failure");
    }
    return CommandDisposition::Failed;
}

} // namespace vi_stance
