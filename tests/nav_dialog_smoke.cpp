#include "logic/mapwidget.h"
#include "logic/navdialog.h"

#include <QApplication>
#include <QInputDialog>
#include <QTimer>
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

    QRect changed;
    for (int y=0;y<named_zones.height();++y)
        for (int x=0;x<named_zones.width();++x)
            if (named_zones.pixel(x,y)!=anonymous_zones.pixel(x,y)) changed |= QRect(x,y,1,1);
    QTimer::singleShot(0, []{
        auto *input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        if (input) {input->setTextValue(QStringLiteral("Кухня"));input->accept();}
    });
    QMouseEvent click(QEvent::MouseButtonDblClick, QPointF(changed.center())/named_zones.devicePixelRatio(),
                      Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(map,&click);
    require(controls->zone_rename().zone_id()==1 && controls->zone_rename().name()=="Кухня" &&
            controls->zone_rename().expected_name()=="Assembly", "Missing rename request");
    require(zone_a->name()=="Assembly", "Label changed before robot confirmed");
    zone_a->set_name("Кухня");runEvents();
    require(!controls->has_zone_rename(), "Confirmed rename not cleared");
    zone_a->set_name("Assembly");runEvents();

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

    button(dialog, "Send goals")->click();
    const auto request = controls->navcontrol();
    require(!request.command_id().empty() && request.has_follow_waypoints() &&
            request.follow_waypoints().waypoints_size() == 2 &&
            std::abs(request.follow_waypoints().waypoints(0).x() - first.x()) < 1e-9 &&
            std::abs(request.follow_waypoints().waypoints(0).y() - first.y()) < 1e-9,
            "UI did not write the clicked waypoints and a fresh request ID");
    auto *status = sensors->mutable_navcontrolstatus();
    status->set_command_id("unrelated");
    status->set_status(Navigation::SUCCESS);
    runEvents();
    require(controls->navcontrol().command_id() == request.command_id(),
            "An unrelated terminal result acknowledged the active route");
    status->set_command_id(request.command_id());
    status->set_status(Navigation::IN_PROGRESS);
    status->mutable_response()->mutable_follow_waypoints_feedback()->set_current_waypoint(1);
    runEvents();
    bool waypoint_visible = false;
    for (auto *label : dialog.findChildren<QLabel *>())
        waypoint_visible |= label->text() == "Navigating to waypoint 2";
    require(waypoint_visible, "Matched waypoint feedback was not displayed");
    button(dialog, "Stop")->click();
    const auto cancel = controls->navcontrol();
    require(cancel.has_cancel_task() && cancel.command_id() != request.command_id(),
            "Stop did not send an independently identified cancel");
    status->set_command_id(cancel.command_id());
    status->set_status(Navigation::CANCELED);
    runEvents();
    require(!controls->has_navcontrol() && button(dialog, "Send goals")->isEnabled(),
            "Matched terminal cancellation did not reset the operator UI");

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
    status->Clear();
    status->set_command_id(controls->navcontrol().command_id());
    status->set_status(Navigation::FAILURE);
    status->set_detail("Nav2 is not running: no navigate_through_poses action server");
    runEvents();
    bool reason_visible = false;
    for (auto *label : dialog.findChildren<QLabel *>())
        reason_visible |= label->text() ==
            "Navigation failed: Nav2 is not running: no navigate_through_poses action server";
    require(reason_visible && !controls->has_navcontrol() && button(dialog, "Send goals")->isEnabled(),
            "Navigation failure reason was not shown or the UI stayed busy");
    controls->Clear();
    sensors->Clear();
    state->Clear();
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
