#include "logic/mapwidget.h"
#include "logic/navdialog.h"

#include <QApplication>
#include <QEventLoop>
#include <QMouseEvent>
#include <QCheckBox>
#include <QToolButton>
#include <QWheelEvent>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

void runEvents(int milliseconds = 160) {
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

QPushButton *button(NavDialog &dialog, const QString &text) {
    for (auto *candidate : dialog.findChildren<QPushButton *>()) {
        if (candidate->text() == text) return candidate;
    }
    throw std::runtime_error("Missing navigation button: " + text.toStdString());
}

void rightClick(MapWidget &map, const QPointF &point) {
    QMouseEvent event(QEvent::MouseButtonPress, point, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(&map, &event);
}

void exercise() {
    auto controls = std::make_shared<Robot::Controls>();
    auto sensors = std::make_shared<Robot::Sensors>();
    auto state = std::make_shared<map_service::GetMapResponse>();
    std::mutex grpc_mutex, map_mutex;
    sensors->mutable_robot_info()->set_robot_id("qt-fixture");
    auto *grid = state->mutable_map();
    grid->set_width(64);
    grid->set_height(48);
    grid->set_resolution(0.05f);
    grid->set_data(std::string(64 * 48, '\0'));
    grid->mutable_origin()->set_position_x(-2.0);
    grid->mutable_origin()->set_position_y(6.0);
    auto *pose = state->mutable_robotpose();
    pose->set_position_x(-1.0);
    pose->set_position_y(7.0);
    pose->set_orientation_w(1.0);

    NavDialog dialog(controls, sensors, state, grpc_mutex, map_mutex);
    dialog.resize(1040, 740);
    dialog.show();
    runEvents();
    auto *map = dialog.findChild<MapWidget *>();
    require(map && map->isEnabled(), "Map did not enable");
    map->setShowGrid(false);
    map->setShowAxis(false);

    const QImage no_zones = map->grab().toImage();
    auto *zone_a = state->mutable_zone_map()->add_zones();
    auto *zone_b = state->mutable_zone_map()->add_zones();
    zone_a->set_id(1);
    zone_b->set_id(4294967297ULL);
    auto rectangle = [](map_service::Zone *zone, double left, double right) {
        zone->mutable_color()->set_b(200);
        const QPointF points[] = {{left, 6.3}, {right, 6.3}, {right, 7.8}, {left, 7.8}};
        for (const auto &point : points) {
            auto *wire = zone->add_chain_code();
            wire->set_x(point.x());
            wire->set_y(point.y());
        }
    };
    rectangle(zone_a, -1.9, -0.5);
    rectangle(zone_b, -0.5, 0.9);
    runEvents();
    const QImage anonymous_zones = map->grab().toImage();
    zone_a->set_name("Assembly");
    zone_a->mutable_centroid()->set_x(-1.2);
    zone_a->mutable_centroid()->set_y(7.2);
    runEvents();
    const QImage named_zones = map->grab().toImage();
    require(named_zones != anonymous_zones, "Metadata-only zone name/centroid did not render");

    auto *passage = zone_a->add_passages();
    passage->set_to_id(999);
    for (const double y : {6.6, 6.9}) {
        auto *point = passage->add_chain_code();
        point->set_x(-0.5);
        point->set_y(y);
    }
    runEvents();
    require(map->grab().toImage() == named_zones, "Dangling passage was drawn");
    passage->set_to_id(zone_b->id());
    runEvents();
    require(map->grab().toImage() != named_zones, "Valid passage geometry did not render");
    auto *expand = dialog.findChild<QToolButton *>("zoneLayerExpand");
    auto *outlines = dialog.findChild<QCheckBox *>("zoneOutlines");
    auto *names = dialog.findChild<QCheckBox *>("zoneNames");
    auto *passages = dialog.findChild<QCheckBox *>("zonePassages");
    require(expand && outlines && names && passages, "Missing independent zone controls");
    require(expand->isChecked() && outlines->isChecked() && names->isChecked() && passages->isChecked(),
            "Zone layers are not enabled by default");
    expand->click();
    require(!outlines->isVisible() && !names->isVisible() && !passages->isVisible() &&
            outlines->isChecked() && names->isChecked() && passages->isChecked(),
            "Collapsing zone controls changed the displayed layer selections");
    expand->click();
    require(outlines->isVisible() && names->isVisible() && passages->isVisible(), "Zone controls did not expand");
    runEvents();

    outlines->setChecked(false);
    names->setChecked(false);
    passages->setChecked(false);
    const auto all_hidden = map->grab().toImage();
    require(all_hidden == no_zones, "Hiding the zone layers changed non-zone content");
    for (auto *option : {outlines, names, passages}) {
        option->setChecked(true);
        require(map->grab().toImage() != all_hidden, "Zone layer cannot be enabled independently");
        option->setChecked(false);
        require(map->grab().toImage() == all_hidden, "Disabling one layer left zone content visible");
        require(!outlines->isChecked() && !names->isChecked() && !passages->isChecked(), "Zone options are coupled");
    }
    outlines->setChecked(true);
    names->setChecked(true);
    passages->setChecked(true);
    state->clear_zone_map();
    runEvents();
    require(map->grab().toImage() == no_zones, "Cleared zones remained visible");

    // A thin concave L has a large bounding box but no room for a label.
    // With only names enabled, it must not paint outside its contour.
    auto *thin = state->mutable_zone_map()->add_zones();
    thin->set_id(3);
    thin->set_name("Long label in a thin concave zone");
    const QPointF thinPoints[] = {{-1.9, 6.3}, {-0.5, 6.3}, {-0.5, 6.31},
                                  {-1.89, 6.31}, {-1.89, 7.8}, {-1.9, 7.8}};
    for (const auto &point : thinPoints) {
        auto *wire = thin->add_chain_code();
        wire->set_x(point.x());
        wire->set_y(point.y());
    }
    outlines->setChecked(false);
    passages->setChecked(false);
    runEvents();
    require(map->grab().toImage() == no_zones, "Zone name overflowed a concave contour");
    state->clear_zone_map();
    outlines->setChecked(true);
    passages->setChecked(true);
    runEvents();

    // A visible map resize resets the existing pan/zoom. Toggling the
    // sidebar disclosure must not cause that resize or change the viewport.
    const QPoint mouse(45, 40);
    QWheelEvent zoom(QPointF(mouse), QPointF(map->mapToGlobal(mouse)), QPoint(), QPoint(0, -120),
                     Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(map, &zoom);
    const auto zoomed_map = map->grab().toImage();
    require(zoomed_map != no_zones, "Zoom fixture did not change the map");
    expand->click();
    runEvents();
    require(map->grab().toImage() == zoomed_map, "Collapsing zone controls reset the map viewport");
    expand->click();
    runEvents();
    require(map->grab().toImage() == zoomed_map, "Expanding zone controls reset the map viewport");

    button(dialog, "Go to robot")->click();

    // A native local append is allowed even before the first point exists.
    const auto beforeAppend = controls->SerializeAsString();
    require(dialog.draftAppendRevision().isEmpty(), "Visible Widgets editor allowed append");
    dialog.hide();
    const auto emptyRevision = dialog.draftAppendRevision();
    const QPointF localFirst(-1., 7.);
    require(!emptyRevision.isEmpty() &&
            !dialog.appendDraftWaypoint(QPointF(qQNaN(), 7.), emptyRevision) &&
            !dialog.appendDraftWaypoint(localFirst, QStringLiteral("old")) &&
            dialog.appendDraftWaypoint(localFirst, emptyRevision) &&
            map->getGoals()->size()==1 && map->getGoals()->front()==localFirst &&
            !dialog.appendDraftWaypoint(localFirst, emptyRevision) &&
            controls->SerializeAsString()==beforeAppend, "Unsafe or missing local append");
    dialog.show();
    button(dialog, "Undo")->click();
    require(map->getGoals()->empty(), "Widgets Undo did not remove first QML point");
    QVector<QPointF> historyTarget;
    require(dialog.draftHistoryTarget(true, historyTarget).isEmpty(),
            "QML history escaped a visible Widgets editor");
    dialog.hide();
    const auto emptyRedo = dialog.draftHistoryTarget(true, historyTarget);
    require(!emptyRedo.isEmpty() && historyTarget == QVector<QPointF>{localFirst} &&
            !dialog.applyDraftHistory(false, emptyRedo) &&
            dialog.applyDraftHistory(true, emptyRedo) &&
            !dialog.applyDraftHistory(true, emptyRedo) &&
            map->getGoals()->size()==1 && map->getGoals()->front()==localFirst,
            "Native Redo did not restore first point through shared history");
    const auto firstUndo=dialog.draftHistoryTarget(false, historyTarget);
    require(!firstUndo.isEmpty() && historyTarget.empty() &&
            dialog.applyDraftHistory(false, firstUndo) &&
            map->getGoals()->empty() &&
            !dialog.applyDraftHistory(false, firstUndo) &&
            controls->SerializeAsString()==beforeAppend,
            "Native Undo did not restore the empty draft or modified transport");
    dialog.show();


    // A click at the centered pose must use the ROS map origin, not widget origin.
    const QPointF center(map->width() / 2., map->height() / 2.);
    rightClick(*map, center);
    require(map->getGoals()->size() == 1, "Right click did not add a waypoint");
    const auto first = map->getGoals()->front();
    require(std::abs(first.x() + 1.0) < 0.02 && std::abs(first.y() - 7.0) < 0.02,
            "Centered click did not produce the expected coordinates in metres");

    // This sample is inside the marker but above/left of its black index text.
    const auto marker = map->grab().toImage();
    const auto dpr = marker.devicePixelRatio();
    const auto color = marker.pixelColor(qRound((center.x() - 4) * dpr), qRound((center.y() - 4) * dpr));
    require(color.red() > 200 && color.green() > 150 && color.blue() < 100,
            "Waypoint marker is displaced from the clicked grid cell");

    rightClick(*map, center + QPointF(45, 15));
    require(map->getGoals()->size() == 2, "Second waypoint not added");
    auto preview = dialog.waypointsForPreview(1);
    require(preview.size() == 1 && preview.front() == first,
            "QML preview did not read the bounded prefix of the Widgets draft");
    preview[0] = QPointF(99.,99.);
    require(map->getGoals()->front() == first && dialog.waypointsForPreview(0).isEmpty(),
            "Reading the preview could mutate the real route");
    button(dialog, "Undo")->click();
    require(map->getGoals()->size() == 1, "Undo did not restore the first waypoint");
    button(dialog, "Redo")->click();
    require(map->getGoals()->size() == 2, "Redo did not restore both waypoints");
    auto *list = dialog.findChild<QListWidget *>();
    require(list && list->count() == 2, "Waypoint list not synchronized");
    list->setCurrentRow(0);
    button(dialog, "Remove selected")->click();
    require(map->getGoals()->size() == 1 && map->getGoals()->front() != first,
            "Removing one waypoint removed the wrong item");
    button(dialog, "Undo")->click();
    require(map->getGoals()->size() == 2 && map->getGoals()->front() == first,
            "Removal could not be undone");

    const auto second = map->getGoals()->back();
    const auto idleControls = controls->SerializeAsString();
    require(dialog.draftEditRevision().isEmpty(), "Visible Widgets draft editor must block QML reorder");
    dialog.hide();
    const auto visibleRevision = dialog.draftEditRevision();
    dialog.show();
    require(!dialog.removeDraftWaypoint(1, visibleRevision) && !dialog.clearDraftWaypoints(visibleRevision), "Visible Widgets editor allowed QML removal");
    dialog.hide();
    const auto editRevision = dialog.draftEditRevision();
    const QPointF revised(first.x()+0.16, first.y()-0.08);
    require(!dialog.editDraftWaypoint(2, revised, QStringLiteral("stale")) &&
            !dialog.editDraftWaypoint(0, revised, editRevision) &&
            !dialog.editDraftWaypoint(1, QPointF(qQNaN(), 0.), editRevision),
            "Local edit accepted an invalid row, revision or coordinate");
    require(dialog.editDraftWaypoint(1, revised, editRevision) &&
            map->getGoals()->front() == revised && map->getGoals()->back() == second &&
            controls->SerializeAsString() == idleControls,
            "Coordinate edit did not preserve shared draft and transport");
    require(!dialog.editDraftWaypoint(1, first, editRevision), "Edit accepted stale revision");
    dialog.show();
    button(dialog, "Undo")->click();
    require(map->getGoals()->front() == first, "Widgets undo failed for local coordinate edit");
    dialog.hide();
    const auto appendRevision = dialog.draftAppendRevision();
    const QPointF third(first.x()+.7, first.y());
    require(dialog.appendDraftWaypoint(third,appendRevision) &&
            map->getGoals()->size()==3 && map->getGoals()->back()==third &&
            controls->SerializeAsString()==idleControls, "Append did not extend the shared draft");
    dialog.show();
    button(dialog, "Undo")->click();
    require(map->getGoals()->size()==2, "Undo did not restore the two-point draft");

    dialog.hide();
    const auto removalRevision = dialog.draftEditRevision();
    require(!dialog.removeDraftWaypoint(0, removalRevision) &&
            !dialog.removeDraftWaypoint(3, removalRevision), "Invalid removal index accepted");
    require(dialog.removeDraftWaypoint(2, removalRevision) &&
            map->getGoals()->size() == 1 && map->getGoals()->front() == first,
            "Local removal did not preserve the other waypoint");
    require(!dialog.removeDraftWaypoint(1, removalRevision), "Stale removal was accepted");
    require(dialog.removeDraftWaypoint(1, dialog.draftEditRevision()) &&
            map->getGoals()->empty() && dialog.draftEditRevision().isEmpty(),
            "Last removal did not leave an empty idle draft");
    require(controls->SerializeAsString() == idleControls, "Local remove touched transport");
    dialog.show();
    button(dialog, "Undo")->click();
    button(dialog, "Undo")->click();
    require(map->getGoals()->size() == 2 && map->getGoals()->back() == second,
            "Widgets undo did not restore the QML removals");
    dialog.hide();
    const auto clearRevision = dialog.draftEditRevision();
    require(!dialog.clearDraftWaypoints(QStringLiteral("stale")) &&
            dialog.clearDraftWaypoints(clearRevision) && map->getGoals()->empty() &&
            !dialog.clearDraftWaypoints(clearRevision) && controls->SerializeAsString()==idleControls,
            "Local clear did not use the current draft or touched transport");
    const auto undoClear = dialog.draftHistoryTarget(false,historyTarget);
    require(!undoClear.isEmpty() && historyTarget.size()==2 &&
            dialog.applyDraftHistory(false,undoClear) && map->getGoals()->front()==first &&
            map->getGoals()->back()==second && controls->SerializeAsString()==idleControls,
            "One undo did not restore the entire cleared draft");
    const auto draftRevision = dialog.draftEditRevision();
    require(!draftRevision.isEmpty(), "Two finite local waypoints should be reorderable when idle");
    require(!dialog.reorderDraftWaypoint(1, -1, draftRevision) &&
            !dialog.reorderDraftWaypoint(1, 2, draftRevision) &&
            !dialog.reorderDraftWaypoint(3, -1, draftRevision),
            "Reorder accepted an out-of-range or nonadjacent move");
    require(dialog.reorderDraftWaypoint(1, 1, draftRevision) &&
            map->getGoals()->front() == second && map->getGoals()->back() == first,
            "Reorder failed to swap the two original coordinates");
    require(!dialog.reorderDraftWaypoint(1, 1, draftRevision) &&
            controls->SerializeAsString() == idleControls,
            "Stale reorder was not rejected or local reorder touched transport");
    dialog.show();
    require(list->item(0)->text().contains(QString::number(second.x(), 'f', 3)),
            "Widgets row did not reflect the shared draft");
    button(dialog, "Undo")->click();
    require(map->getGoals()->front() == first, "Widgets undo did not undo QML reorder");
    button(dialog, "Redo")->click();
    require(map->getGoals()->front() == second, "Widgets redo did not redo QML reorder");
    button(dialog, "Undo")->click();
    QCheckBox *patrol = nullptr;
    for (auto *toggle : dialog.findChildren<QCheckBox *>())
        if (toggle->text() == "Patrol") patrol = toggle;
    require(patrol, "Missing patrol checkbox");
    patrol->click();
    dialog.hide();
    require(dialog.draftHistoryTarget(false,historyTarget).isEmpty() &&
            dialog.draftHistoryTarget(true,historyTarget).isEmpty() &&
            dialog.draftEditRevision().isEmpty() && dialog.draftAppendRevision().isEmpty() &&
            !dialog.appendDraftWaypoint(third, appendRevision) && !dialog.removeDraftWaypoint(1, draftRevision) && !dialog.clearDraftWaypoints(draftRevision),
            "An armed patrol allowed QML draft edits");
    dialog.show();
    patrol->click();
    dialog.hide();
    const auto beforeSendRevision = dialog.draftEditRevision();
    const auto beforeSendAppend = dialog.draftAppendRevision();
    dialog.show();

    button(dialog, "Send goals")->click();
    const auto request = controls->navcontrol();
    require(!request.command_id().empty() && request.has_follow_waypoints() &&
            request.follow_waypoints().waypoints_size() == 2 &&
            std::abs(request.follow_waypoints().waypoints(0).x() - first.x()) < 1e-9 &&
            std::abs(request.follow_waypoints().waypoints(0).y() - first.y()) < 1e-9,
            "UI did not write the clicked waypoints and a fresh request ID");
    require(dialog.navigationStatusForPreview() == "Waiting for navigation result",
            "A locally queued route was presented as acknowledged");
    auto *status = sensors->mutable_navcontrolstatus();
    status->set_command_id("unrelated");
    status->set_status(Navigation::SUCCESS);
    runEvents();
    require(controls->navcontrol().command_id() == request.command_id(),
            "An unrelated terminal result acknowledged the active route");
    require(dialog.navigationStatusForPreview() == "Waiting for navigation result",
            "Unrelated terminal reply changed the QML preview");
    dialog.hide(); // QML can observe while the Widgets command poll is stopped.
    require(dialog.draftHistoryTarget(false,historyTarget).isEmpty() &&
            dialog.draftHistoryTarget(true,historyTarget).isEmpty() &&
            dialog.draftEditRevision().isEmpty() && dialog.draftAppendRevision().isEmpty() &&
            !dialog.appendDraftWaypoint(third, beforeSendAppend) &&
            !dialog.reorderDraftWaypoint(1, 1, beforeSendRevision) &&
            !dialog.removeDraftWaypoint(1, beforeSendRevision) && !dialog.clearDraftWaypoints(beforeSendRevision),
            "Local reorder was allowed while awaiting route acceptance");
    status->set_command_id(request.command_id());
    status->set_status(Navigation::IN_PROGRESS);
    require(dialog.navigationStatusForPreview() == "Robot reports navigation in progress",
            "Matched in-progress reply without waypoint did not render accurately");
    status->mutable_response()->mutable_follow_waypoints_feedback()->set_current_waypoint(1);
    require(dialog.navigationStatusForPreview() == "Navigating to waypoint 2",
            "Hidden Widgets dialog did not expose matched waypoint feedback");
    require(controls->navcontrol().SerializeAsString() == request.SerializeAsString(),
            "Read-only QML observation changed the pending route command");
    dialog.show();
    runEvents();
    bool waypoint_visible = false;
    for (auto *label : dialog.findChildren<QLabel *>())
        waypoint_visible |= label->text() == "Navigating to waypoint 2";
    require(waypoint_visible, "Matched waypoint feedback was not displayed");
    button(dialog, "Stop")->click();
    const auto cancel = controls->navcontrol();
    dialog.hide();
    require(dialog.draftHistoryTarget(false,historyTarget).isEmpty() &&
            dialog.draftHistoryTarget(true,historyTarget).isEmpty() &&
            dialog.draftEditRevision().isEmpty() && dialog.draftAppendRevision().isEmpty() &&
            !dialog.appendDraftWaypoint(third, beforeSendAppend) &&
            !dialog.reorderDraftWaypoint(1, 1, beforeSendRevision) &&
            !dialog.removeDraftWaypoint(1, beforeSendRevision) && !dialog.clearDraftWaypoints(beforeSendRevision) &&
            controls->navcontrol().SerializeAsString() == cancel.SerializeAsString(),
            "Local reorder was allowed while awaiting cancel or touched the cancel");
    dialog.show();
    require(cancel.has_cancel_task() && cancel.command_id() != request.command_id(),
            "Stop did not send an independently identified cancel");
    require(dialog.navigationStatusForPreview() == "Waiting for cancellation result",
            "Local cancel or old route feedback was treated as an acknowledged stop");
    status->set_command_id(cancel.command_id());
    require(dialog.navigationStatusForPreview() == "Waiting for cancellation result",
            "A nonterminal cancellation reply was treated as a stop");
    status->set_status(Navigation::SUCCESS);
    require(dialog.navigationStatusForPreview() == "Navigation completed; cancellation not confirmed",
            "A terminal success racing with cancellation was mislabeled");
    status->set_status(Navigation::CANCELED);
    require(dialog.navigationStatusForPreview() == "Navigation canceled" && controls->has_navcontrol(),
            "Read-only preview did not report confirmed cancellation or consumed the command");
    runEvents();
    require(!controls->has_navcontrol() && button(dialog, "Send goals")->isEnabled(),
            "Matched terminal cancellation did not reset the operator UI");
    sensors->clear_navcontrolstatus(); // Agent can acknowledge that the request was consumed.
    require(dialog.navigationStatusForPreview() == "Last command: Navigation canceled",
            "Opening the preview after Widgets consumed the result lost the terminal outcome");

    // Result labels can affect the layout. Recenter in the current
    // viewport before checking a metadata change without a resize.
    map->setFixedSize(map->size());
    button(dialog, "Go to robot")->click();
    const QPointF metadata_click(map->width() / 2., map->height() / 2.);
    grid->mutable_origin()->set_position_x(-1.5);
    runEvents();
    rightClick(*map, metadata_click);
    require(map->getGoals()->size() == 3 &&
            std::abs(map->getGoals()->back().x() - (first.x() + 0.5)) < 0.02,
            "Metadata-only map update left stale world coordinates");
    button(dialog, "Clear waypoints")->click();
    require(map->getGoals()->empty(), "Clear did not remove waypoints");
    button(dialog, "Undo")->click();
    require(map->getGoals()->size() == 3, "Clear could not be undone");
    for (auto *mode : dialog.findChildren<QRadioButton *>()) {
        if (mode->text() == "Go Through Poses") mode->click();
    }
    button(dialog, "Send goals")->click();
    require(controls->navcontrol().has_go_through_poses() &&
            controls->navcontrol().go_through_poses().poses_size() == 3 &&
            controls->navcontrol().command_id() != request.command_id(),
            "Go Through Poses did not serialize the ordered list with a new ID");
    status = sensors->mutable_navcontrolstatus();
    status->Clear();
    status->set_command_id(controls->navcontrol().command_id());
    status->set_status(Navigation::SUCCESS);
    require(dialog.navigationStatusForPreview() == "Navigation completed",
            "Matched terminal success did not show route completion");
    status->set_status(Navigation::FAILURE);
    status->set_detail("Nav2 is not running: no navigate_through_poses action server");
    const QString failure = "Navigation failed: Nav2 is not running: no navigate_through_poses action server";
    require(dialog.navigationStatusForPreview() == failure, "Preview lost the failure detail");
    runEvents();
    const auto widgetsShows = [&](const QString &message) {
        for (auto *label : dialog.findChildren<QLabel *>())
            if (label->text() == message) return true;
        return false;
    };
    require(widgetsShows(failure) && dialog.navigationStatusForPreview() == "Last command: " + failure &&
            !controls->has_navcontrol() && button(dialog, "Send goals")->isEnabled(),
            "Navigation failure outcome disagreed across views or UI did not recover");

    sensors->clear_navcontrolstatus();
    button(dialog, "Send goals")->click();
    require(controls->has_navcontrol() && dialog.navigationStatusForPreview() == "Waiting for navigation result",
            "A fresh command without reply was not waiting");
    runEvents(4700);
    require(controls->has_navcontrol() && dialog.navigationStatusForPreview() == "Waiting for navigation result",
            "Navigation timed out before the dev deadline");
    runEvents(650);
    const QString timeout = "Navigation not accepted: the robot did not answer "
                            "(rc_agent without navigation support or not allowed without TLS)";
    require(!controls->has_navcontrol() && widgetsShows(timeout) &&
            dialog.navigationStatusForPreview() == "Last command: " + timeout,
            "No-reply deadline did not clear the request and report the same result in both views");

    button(dialog, "Send goals")->click();
    require(controls->has_navcontrol(), "No-reply timeout left navigation stuck");
    controls->Clear();
    sensors->Clear();
    state->Clear();
    require(dialog.navigationStatusForPreview() == "Connection lost; navigation result unavailable",
            "Transport teardown showed stale execution state");
    runEvents();
    require(!map->isEnabled(), "Map actions stayed enabled after disconnect");
    rightClick(*map, center);
    require(map->getGoals()->size() == 3 && !controls->has_navcontrol(),
            "Disconnected map accepted a click or kept a navigation request");
    std::cout << "Qt offscreen navigation: map geometry, points, history, feedback, Stop and disconnect PASS\n";
}
} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        exercise();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
