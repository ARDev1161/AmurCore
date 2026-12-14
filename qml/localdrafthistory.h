#pragma once

class DashboardWidget;
class NavDialog;

// Bind only local draft clear and history; listeners supply the current map snapshot.
void bindLocalDraftHistory(DashboardWidget &dashboard, NavDialog *navigation);
