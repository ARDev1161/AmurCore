#include "localdrafthistory.h"

#include "dashboardwidget.h"
#include "logic/navdialog.h"

#include <QPointer>

void bindLocalDraftHistory(DashboardWidget &dashboard, NavDialog *navigation)
{
    const QPointer<NavDialog> draft(navigation);
    QObject::connect(&dashboard, &DashboardWidget::draftClearRequested, &dashboard,
                     [&dashboard, draft](const QString &revision) {
        emit dashboard.mapPreviewRefreshRequested();
        const auto source = dashboard.draftClearSource(revision);
        if (draft && !source.isEmpty() && draft->clearDraftWaypoints(source))
            emit dashboard.mapPreviewRefreshRequested();
    });
    QObject::connect(&dashboard, &DashboardWidget::draftHistoryRequested, &dashboard,
                     [&dashboard, draft](bool redo, const QString &revision) {
        // Refresh before validating the choice; the map can change while the
        // operator is deciding, and the history target may no longer be visible.
        emit dashboard.mapPreviewRefreshRequested();
        const auto source = dashboard.draftHistorySource(redo, revision);
        if (draft && !source.isEmpty() && draft->applyDraftHistory(redo, source))
            emit dashboard.mapPreviewRefreshRequested();
    });
}
