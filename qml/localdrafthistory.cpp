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

void bindLocalDraftCoordinate(DashboardWidget &dashboard, NavDialog *navigation)
{
    const QPointer<NavDialog> draft(navigation);
    QObject::connect(&dashboard, &DashboardWidget::draftWaypointEditRequested, &dashboard,
                     [&dashboard, draft](int ordinal, double x, double y, const QString &revision) {
        emit dashboard.mapPreviewRefreshRequested();
        if (draft && dashboard.allowsDraftWaypointEdit(ordinal,x,y,revision) &&
            draft->editDraftWaypoint(ordinal,QPointF(x,y),dashboard.draftEditRevision()))
            emit dashboard.mapPreviewRefreshRequested();
    });
}

void bindLocalDraftRows(DashboardWidget &dashboard, NavDialog *navigation)
{
    const QPointer<NavDialog> draft(navigation);
    QObject::connect(&dashboard, &DashboardWidget::draftWaypointReorderRequested, &dashboard,
                     [&dashboard, draft](int ordinal, int direction, const QString &revision) {
        if (!draft || !draft->reorderDraftWaypoint(ordinal, direction, revision))
            return;
        const auto movedRevision = draft->draftEditRevision();
        emit dashboard.mapPreviewRefreshRequested();
        // A new selection is allowed only for the successful mutation's snapshot.
        if (!movedRevision.isEmpty() && dashboard.draftEditRevision() == movedRevision)
            emit dashboard.draftWaypointReordered(ordinal + direction, movedRevision);
    });
    QObject::connect(&dashboard, &DashboardWidget::draftWaypointRemoveRequested, &dashboard,
                     [&dashboard, draft](int ordinal, const QString &revision) {
        if (draft && draft->removeDraftWaypoint(ordinal, revision))
            emit dashboard.mapPreviewRefreshRequested();
    });
}
