#pragma once

class DashboardWidget;
class NavDialog;

// Bind only local draft clear and history; listeners supply the current map snapshot.
void bindLocalDraftHistory(DashboardWidget &dashboard, NavDialog *navigation);
// Bind the coordinate form to the current map epoch and local draft.
void bindLocalDraftCoordinate(DashboardWidget &dashboard, NavDialog *navigation);
// Bind the local row operations shared with Widgets.
void bindLocalDraftRows(DashboardWidget &dashboard, NavDialog *navigation);
