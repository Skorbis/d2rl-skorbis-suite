// Status HUD - the loader services the module uses, queried once.
// From Buff HUD 1.1.0 by MindH1ve, MIT - licenses/LICENSE-BuffHUD.txt.
#pragma once

#include <D2RLPlugin/api.h>

namespace BuffPanel::Core {

struct ServiceRegistry final {
    const D2RL::PluginContext* context{};
    const D2RL::PanelService* panels{};
    const D2RL::CustomTableService* customTables{};
    const D2RL::LifecycleService* lifecycle{};
    const D2RL::ThreadService* threads{};
    const D2RL::WidgetService* widgets{};
    const D2RL::DataTableService* dataTables{};
    const D2RL::LocalizationService* localization{};
    const D2RL::UnitService* units{};
    const D2RL::CombatService* combat{};
};

[[nodiscard]] bool InitializeServices(const D2RL::PluginContext* context) noexcept;
void ShutdownServices() noexcept;
[[nodiscard]] const ServiceRegistry& Services() noexcept;

// Data-table/localization services may be unavailable during the earliest load
// phase. Re-query them at the point of use and cache them once active.
[[nodiscard]] const D2RL::LocalizationService* LocalizationService() noexcept;
[[nodiscard]] const D2RL::DataTableService* DataTableService() noexcept;

} // namespace BuffPanel::Core
