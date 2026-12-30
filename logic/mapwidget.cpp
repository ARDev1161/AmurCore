#include "mapwidget.h"
#include <QFontMetrics>
#include <QPainterPath>
#include <algorithm>
#include <unordered_set>
#include <QPainter>
#include <QDebug>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QtMath>
#include <QPolygonF>

MapWidget::MapWidget(std::shared_ptr<std::vector<QPointF>> navListGoals, QWidget* parent)
    : m_goalsWorld(navListGoals),
      QWidget(parent),
      m_scaleFactor(1.0),
      m_minScale(0.1),
      m_maxScale(10.0),
      m_offset(0, 0),
      m_panning(false),
      m_robot_x(0.0f),
      m_robot_y(0.0f),
      m_robot_theta(0.0),
      m_mapResolution(0.05) // Примерная начальная разрешающая способность (метр/пиксель)
{
    setMouseTracking(true);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);

    // Загрузка изображения робота из ресурсов
    if(!m_robotPixmap.load(":/images/robot.png")) {
        qWarning() << "Couldn't load image of robot. Creating default triangle";
        // Создаём треугольник по умолчанию
        m_robotPixmap = QPixmap(20, 20);
        m_robotPixmap.fill(Qt::transparent);
        QPainter painter(&m_robotPixmap);
        painter.setBrush(Qt::green);
        QPoint points[3] = { QPoint(10, 0), QPoint(0, 20), QPoint(20, 20) };
        painter.drawPolygon(points, 3);
    }

    setupLayers();
}


MapWidget::~MapWidget()
{
    // Очистка ресурсов, если необходимо
}

void MapWidget::setMapData(const std::vector<int8_t>& data,
                           int width, int height,
                           double resolution,
                           double originX, double originY)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    // Проверка валидности
    if (width <= 0 || height <= 0 || data.empty() || !std::isfinite(resolution) || resolution <= 0.0 ||
        !std::isfinite(originX) || !std::isfinite(originY)) {
        m_mapImage = QImage();
        m_firstMapLoaded = false;
        update();
        return;
    }

    const std::size_t expectedSize = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (data.size() != expectedSize) {
        qWarning() << "MapWidget::setMapData size mismatch:" << data.size()
                   << "vs" << expectedSize << "for" << width << "x" << height;
        m_mapImage = QImage();
        m_firstMapLoaded = false;
        update();
        return;
    }

    // Сохраняем параметры
    m_mapResolution = resolution;
    m_originX = originX;
    m_originY = originY;

    // Создаём QImage с форматом ARGB32
    QImage newImage(width, height, QImage::Format_ARGB32);
    newImage.fill(Qt::white); // Заполняем белым фоном

    // Обработка данных карты
    for(int y = 0; y < height; ++y) {
        for(int x = 0; x < width; ++x) {
            int index = y * width + x;
            int8_t val = data[index];

            QColor color;
            if(val < 0) {
                // Неизвестная область
                color = QColor(128, 128, 128); // Серый
            }
            else {
                // val от 0 до 100
                // Линейная интерполяция: 0 -> белый, 100 -> чёрный
                int shade = 255 - static_cast<int>(2.55 * val);
                color = QColor(shade, shade, shade);
            }

            newImage.setPixelColor(x, y, color);
        }
    }

    // Отражаем изображение по вертикали, чтобы соответствовать системе координат Qt
    m_mapImage = newImage.mirrored(false, true);

    // --- Вызываем автоподгонку ТОЛЬКО при первом отображении ---
    if (!m_firstMapLoaded) {
        // Вписать карту в размеры виджета один раз
        QSize widgetSize = size();
        updateScaleOnResize(widgetSize.width(), widgetSize.height());
        m_firstMapLoaded = true;
    }

    // Инициируем перерисовку виджета
    update();
}

void MapWidget::fitMapToWidget()
{
    if (m_mapImage.isNull()) {
        return; // Нет карты — нечего вписывать
    }
    QSize widgetSize = size();
    updateScaleOnResize(widgetSize.width(), widgetSize.height());
    update();
}

void MapWidget::setRobotLocation(double posX, double posY) {
    m_robot_x = posX;
    m_robot_y = posY;
}

void MapWidget::setRobotOrientation(PoseQuaternion quaternion) {
    // Конвертация кватерниона в угол поворота (yaw)
    double siny_cosp = 2.0 * (quaternion.w * quaternion.z + quaternion.x * quaternion.y);
    double cosy_cosp = 1.0 - 2.0 * (quaternion.y * quaternion.y + quaternion.z * quaternion.z);
    double yaw = std::atan2(siny_cosp, cosy_cosp);
    m_robot_theta = -yaw + M_PI / 2.0;
}

void MapWidget::setRobotOrientation(double yaw)
{
    m_robot_theta = yaw;
}

void MapWidget::setRobotPose(double posX, double posY, PoseQuaternion quaternion)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    setRobotLocation(posX, posY);
    setRobotOrientation(quaternion);
    m_hasRobotPose = true;
}

void MapWidget::clearRobotPose()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_hasRobotPose = false;
}

void MapWidget::setZones(const std::vector<ZoneOverlay> &zones)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_zones = zones;
    update();
}

void MapWidget::setPaths(const QVector<QPointF> &plan, const QVector<QPointF> &localPlan)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_plan = plan;
    m_localPlan = localPlan;
    update();
}

void MapWidget::drawPathLayer(QPainter &painter)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_showPath || m_mapImage.isNull() || (m_plan.size() < 2 && m_localPlan.size() < 2))
        return;

    // Drawn in widget coordinates like the robot marker, so the line keeps
    // its width at any zoom.
    const auto toWidget = [this](const QVector<QPointF> &world) {
        QPolygonF line;
        line.reserve(world.size());
        for (const auto &p : world) line << mapToWidget(worldToMap(p));
        return line;
    };
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::NoBrush);
    if (m_plan.size() >= 2) {
        QPen pen(QColor(0, 170, 255, 220));
        pen.setWidthF(3.0);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawPolyline(toWidget(m_plan));
    }
    if (m_localPlan.size() >= 2) {
        QPen pen(QColor(255, 140, 0, 230));
        pen.setWidthF(2.0);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawPolyline(toWidget(m_localPlan));
    }
    painter.restore();
}

const std::shared_ptr<std::vector<QPointF> > &MapWidget::getGoals() const
{
    return m_goalsWorld;
}

void MapWidget::drawGrid(QPainter &painter)
{
    // Настройка "косметического" пера,
    // чтобы толщина линий оставалась 1 пиксель независимо от scale
    QPen gridPen(Qt::gray, 1.0, Qt::SolidLine);
    gridPen.setCosmetic(true);
    painter.setPen(gridPen);

    // Ширина/высота карты в метрах
    double mapWidthM  = m_mapImage.width()  * m_mapResolution;
    double mapHeightM = m_mapImage.height() * m_mapResolution;

    // Границы мира, которые покрывает карта
    double minX = m_originX;
    double maxX = m_originX + mapWidthM;
    double minY = m_originY;
    double maxY = m_originY + mapHeightM;

    // Целочисленные границы сетки
    int iMin = static_cast<int>(std::floor(minX));
    int iMax = static_cast<int>(std::ceil(maxX));
    int jMin = static_cast<int>(std::floor(minY));
    int jMax = static_cast<int>(std::ceil(maxY));

    // Рисуем вертикальные линии x = i
    for (int i = iMin; i <= iMax; ++i) {
        // Переводим "i метров" → пиксели карты
        double px = (i - m_originX) / m_mapResolution;

        // Пропускаем, если px за границей картинки:
        if (px < 0.0 || px > m_mapImage.width())
            continue;

        // Линия сверху вниз (учитывая, что в QImage(0,0) – верх)
        painter.drawLine(QPointF(px, 0),
                         QPointF(px, m_mapImage.height()));
    }

    // Рисуем горизонтальные линии y = j
    for (int j = jMin; j <= jMax; ++j) {
        // Если карта "перевёрнута" через mirrored(false, true),
        // то для Y обычно используем (height - 1 - (...))
        double py = (m_mapImage.height() - 1)
                    - ((j - m_originY) / m_mapResolution);

        // Пропускаем, если py за границей картинки:
        if (py < 0.0 || py > m_mapImage.height())
            continue;

        painter.drawLine(QPointF(0, py),
                         QPointF(m_mapImage.width(), py));
    }
}

void MapWidget::drawAxis(QPainter &painter)
{
    if (m_mapImage.isNull()) {
        return;
    }

    QPointF origin = mapToWidget(worldToMap(QPointF(0.0, 0.0)));

    // Рисуем ось X (красная линия)
    QPen penX(Qt::red);
    penX.setWidth(2);
    painter.setPen(penX);
    painter.drawLine(origin, origin + QPoint(20, 0));

    // Рисуем ось Y (зелёная линия)
    QPen penY(Qt::green);
    penY.setWidth(2);
    painter.setPen(penY);
    // В экранной системе координат Y растет вниз, поэтому для оси Y вверх отнимаем значение по Y.
    painter.drawLine(origin, origin - QPoint(0, 20));
}

void MapWidget::drawMapLayer(QPainter &painter)
{
    if(m_mapImage.isNull())
        return;

    withMapTransform(painter, [this](QPainter &mapPainter) {
        mapPainter.drawImage(0, 0, m_mapImage);
    });
}

void MapWidget::drawZonesLayer(QPainter &painter)
{
    if (!m_showZoneOutlines || m_mapImage.isNull())
        return;

    withMapTransform(painter, [this](QPainter &mapPainter) {
        drawZones(mapPainter);
    });
}

void MapWidget::drawGridLayer(QPainter &painter)
{
    if(!m_showGrid || m_mapImage.isNull())
        return;

    withMapTransform(painter, [this](QPainter &mapPainter) {
        drawGrid(mapPainter);
    });
}

void MapWidget::drawAxisLayer(QPainter &painter)
{
    if(!m_showAxis)
        return;
    drawAxis(painter);
}

void MapWidget::drawRobotLayer(QPainter &painter)
{
    drawRobot(painter);
}

void MapWidget::drawWaypointsLayer(QPainter &painter)
{
    drawWaypoints(painter);
}

void MapWidget::drawZones(QPainter &painter)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_mapImage.isNull() || m_zones.empty())
        return;

    for (const auto &zone : m_zones) {
        if (zone.contour.size() < 3)
            continue;

        QPolygonF poly;
        poly.reserve(zone.contour.size());
        for (const auto &pt : zone.contour) {
            QPointF mapPt = worldToMap(pt);
            poly << mapPt;
        }

        QColor fill = zone.color.darker(140);
        fill.setAlpha(140);
        QColor stroke = zone.color.darker(200);
        stroke.setAlpha(220);
        QPen pen(stroke);

        pen.setCosmetic(true);
        pen.setWidth(1);
        painter.setPen(pen);
        painter.setBrush(QBrush(fill));
        painter.drawPolygon(poly);
    }
}


namespace {
std::optional<QPointF> labelAnchor(const QPolygonF &polygon, const std::optional<QPointF> &centroid)
{
    if (centroid && polygon.containsPoint(*centroid, Qt::OddEvenFill)) return centroid;
    const QRectF bounds = polygon.boundingRect();
    if (polygon.containsPoint(bounds.center(), Qt::OddEvenFill)) return bounds.center();

    // Concave zones may have a bounding-box center outside the contour.
    // Find the center of a wide interior span instead of placing the label
    // in a neighboring zone. Sample away from the top/bottom boundaries.
    double bestWidth = 0.0;
    std::optional<QPointF> best;
    for (int i = 1; i <= 9; ++i) {
        const double y = bounds.top() + bounds.height() * i / 10.0;
        QVector<double> crossings;
        for (int j = 0; j < polygon.size(); ++j) {
            const auto &a = polygon[j];
            const auto &b = polygon[(j + 1) % polygon.size()];
            if ((a.y() > y) != (b.y() > y))
                crossings.append(a.x() + (b.x() - a.x()) * (y - a.y()) / (b.y() - a.y()));
        }
        std::sort(crossings.begin(), crossings.end());
        for (int j = 1; j < crossings.size(); j += 2) {
            const double width = crossings[j] - crossings[j - 1];
            if (width > bestWidth) {
                const QPointF point((crossings[j] + crossings[j - 1]) / 2.0, y);
                if (polygon.containsPoint(point, Qt::OddEvenFill)) {
                    bestWidth = width;
                    best = point;
                }
            }
        }
    }
    return best;
}
}

void MapWidget::drawZoneAnnotations(QPainter &painter)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    labelHits_.clear();
    if (m_mapImage.isNull() || m_zones.empty() || (!m_showZoneNames && !m_showZonePassages)) return;

    const auto screen = [this](const QPointF &world) { return mapToWidget(worldToMap(world)); };
    std::unordered_set<std::uint64_t> knownZones;
    for (const auto &zone : m_zones)
        if (zone.id != 0 && zone.contour.size() >= 3) knownZones.insert(zone.id);

    painter.save();
    painter.setClipRect(QRectF(mapToWidget(QPointF()), mapToWidget(QPointF(m_mapImage.width(), m_mapImage.height()))));
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (m_showZonePassages) {
        for (const auto &zone : m_zones) {
            if (!knownZones.count(zone.id)) continue;
            for (const auto &passage : zone.passages) {
                if (passage.targetId == zone.id || !knownZones.count(passage.targetId) || passage.geometry.isEmpty())
                    continue;
                QPolygonF line;
                for (const auto &point : passage.geometry) line << screen(point);
                // Passage chain codes describe the opening, not a path from a
                // zone centroid. Draw exactly the supplied geometry.
                if (line.size() > 1) {
                    painter.setPen(QPen(QColor(36, 26, 10), 4.5, Qt::SolidLine, Qt::RoundCap));
                    painter.drawPolyline(line);
                    painter.setPen(QPen(QColor(255, 189, 50), 2.5, Qt::SolidLine, Qt::RoundCap));
                    painter.drawPolyline(line);
                }
                const QPointF point = line.size() > 1 ? (line[0] + line[1]) / 2.0 : line[0];
                QPolygonF marker;
                marker << point + QPointF(0, -5) << point + QPointF(5, 0)
                       << point + QPointF(0, 5) << point + QPointF(-5, 0);
                painter.setPen(QPen(QColor(36, 26, 10), 1.2));
                painter.setBrush(QColor(255, 189, 50));
                painter.drawPolygon(marker);
            }
        }
    }

    if (m_showZoneNames) {
        const QFontMetrics metrics(painter.font());
        QVector<QRectF> labels;
        for (const auto &zone : m_zones) {
            if (zone.contour.size() < 3 || zone.name.isEmpty()) continue;
            QPolygonF polygon;
            for (const auto &point : zone.contour) polygon << screen(point);
            const QRectF bounds = polygon.boundingRect();
            if (!bounds.intersects(rect()) || bounds.height() < metrics.height() + 6 || bounds.width() < 40)
                continue; // At whole-map zoom, do not stack unreadable labels.
            const auto centroid = zone.centroid ? std::optional<QPointF>(screen(*zone.centroid)) : std::nullopt;
            const auto anchor = labelAnchor(polygon, centroid);
            if (!anchor) continue;
            const auto label = metrics.elidedText(zone.name, Qt::ElideRight, static_cast<int>(qMin(bounds.width() - 8, 220.0)));
            const QSizeF size(metrics.horizontalAdvance(label) + 8, metrics.height() + 6);
            const QRectF box(*anchor - QPointF(size.width() / 2, size.height() / 2), size);
            QPainterPath interior;
            interior.addPolygon(polygon);
            interior.closeSubpath();
            // A center inside a concave contour does not guarantee that the
            // label rectangle is inside it. Hide labels that cannot fit.
            if (!QRectF(rect()).contains(box) || !interior.contains(box) ||
                std::any_of(labels.cbegin(), labels.cend(), [&box](const QRectF &other) { return box.intersects(other); }))
                continue;
            labelHits_.push_back({box, zone.id, zone.name});
            labels.append(box.adjusted(-3, -3, 3, 3));
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(22, 25, 31, 224));
            painter.drawRoundedRect(box, 3, 3);
            painter.setPen(Qt::white);
            painter.drawText(box, Qt::AlignCenter, label);
        }
    }
    painter.restore();
}

void MapWidget::drawRobot(QPainter &painter)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_mapImage.isNull() || !m_hasRobotPose) return;

    const auto robotScreen = mapToWidget(worldToMap(QPointF(m_robot_x, m_robot_y)));

    // Определяем размер робота в пикселях
    double robot_size = 20.0;
    QPixmap scaledPixmap = m_robotPixmap.scaled(robot_size, robot_size,
                                                Qt::KeepAspectRatio,
                                                Qt::SmoothTransformation);

    // Создаём трансформацию для робота
    QTransform transform;
    transform.translate(robotScreen.x(), robotScreen.y());
    transform.rotateRadians(m_robot_theta);

    painter.save();
    // Применяем трансформацию
    painter.setTransform(transform, true); // Сохраняем существующие трансформации

    QPointF topLeft(-robot_size/2, -robot_size/2);
    painter.drawPixmap(topLeft, scaledPixmap);

    painter.restore();
}

void MapWidget::drawWaypoints(QPainter &painter)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    // Если нет целей, выходим
    if (m_mapImage.isNull() || !m_goalsWorld || m_goalsWorld->empty()) {
        return;
    }

    // Настройка пера и кисти для маркера
    QPen markerPen(Qt::red);
    markerPen.setWidth(2);  // толщина контура
    painter.setPen(markerPen);

    QBrush markerBrush(Qt::yellow);
    painter.setBrush(markerBrush);

    // Для подписей используем другой цвет пера
    QPen textPen(Qt::black);

    // Радиус маркера в пикселях (на экране)
    int markerRadius = 7;

    // Нумерация целей
    int goalIndex = 1;

    // Проходим по всем целям
    for (const QPointF &goal : *m_goalsWorld)
    {
        const auto screenPoint = mapToWidget(worldToMap(goal));

        // 3) Рисуем маркер (кружок) постоянного радиуса
        painter.drawEllipse(screenPoint, markerRadius, markerRadius);

        // 4) Подписываем индекс (в центре или чуть смещён)
        painter.setPen(textPen);

        // Сместим текст, чтобы он был виден:
        double shiftX = -markerRadius / 2.0;
        double shiftY = markerRadius / 2.0;
        // Если двузначные индексы – можно сместить сильнее.

        painter.drawText(screenPoint + QPointF(shiftX, shiftY),
                         QString::number(goalIndex));

        // Восстанавливаем перо для контура кружка (если оно сбилось)
        painter.setPen(markerPen);

        ++goalIndex;
    }
}

void MapWidget::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    for(auto &layer : m_layers) {
        layer(painter);
    }
}

void MapWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    QSize widgetSize = event->size();
    updateScaleOnResize(widgetSize.width(), widgetSize.height());
    update();
}

QPointF MapWidget::widgetToWorld(const QPointF &point) const {
    // Переводим координаты виджета в координаты карты (пиксели)
    QPointF pixel = (point - m_offset) / m_scaleFactor;
    // Переводим пиксельные координаты в мировые (в метрах)
    double world_x = pixel.x() * m_mapResolution + m_originX;
    double world_y = ( (m_mapImage.height() - 1) - pixel.y() )
            * m_mapResolution + m_originY;

    return QPointF(world_x, world_y);
}

QPointF MapWidget::widgetToMap(const QPointF &p) const
{
    // Перевод из координат виджета в координаты карты (пиксели)
    return (p - m_offset) / m_scaleFactor;
}

QPointF MapWidget::worldToMap(const QPointF &world) const
{
    double px = (world.x() - m_originX) / m_mapResolution;
    double py = (m_mapImage.height() - 1)
                - ((world.y() - m_originY) / m_mapResolution);
    return QPointF(px, py);
}

QPointF MapWidget::mapToWidget(const QPointF &mapPt) const
{
    // Обратное преобразование: из пикселей карты в координаты виджета
    return mapPt * m_scaleFactor + m_offset;
}

void MapWidget::centerOnRobot()
{
    if (m_mapImage.isNull() || !m_hasRobotPose) return;

    const auto robotMap = worldToMap(QPointF(m_robot_x, m_robot_y));

    // 2) Центр виджета
    QPointF widgetCenter(width()/2.0, height()/2.0);

    // 3) При рисовании мы делаем:
    //    screenXY = m_offset + ( mapXY * m_scaleFactor )
    // Хотим, чтобы screenXY = widgetCenter
    // => m_offset = widgetCenter - mapXY * m_scaleFactor

    QPointF desiredOffset = widgetCenter
                            - QPointF(robotMap.x() * m_scaleFactor,
                                      robotMap.y() * m_scaleFactor);
    m_offset = desiredOffset.toPoint();

    update();
}

void MapWidget::setShowGrid(bool enable)
{
    m_showGrid = enable;
    update();
}

void MapWidget::setShowAxis(bool enable)
{
    m_showAxis = enable;
    update();
}

void MapWidget::setShowZoneOutlines(bool enable)
{
    m_showZoneOutlines = enable;
    update();
}

void MapWidget::setShowZoneNames(bool enable)
{
    m_showZoneNames = enable;
    update();
}

void MapWidget::setShowZonePassages(bool enable)
{
    m_showZonePassages = enable;
    update();
}

void MapWidget::setShowPath(bool enable)
{
    m_showPath = enable;
    update();
}

void MapWidget::setupLayers()
{
    m_layers.clear();
    m_layers.emplace_back([this](QPainter& painter){ drawMapLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawZonesLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawGridLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawAxisLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawZoneAnnotations(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawPathLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawRobotLayer(painter); });
    m_layers.emplace_back([this](QPainter& painter){ drawWaypointsLayer(painter); });
}

void MapWidget::withMapTransform(QPainter &painter, const std::function<void(QPainter&)> &drawFn)
{
    painter.save();
    painter.translate(m_offset);
    painter.scale(m_scaleFactor, m_scaleFactor);
    drawFn(painter);
    painter.restore();
}

void MapWidget::wheelEvent(QWheelEvent* event)
{
    if(m_mapImage.isNull()) {
        event->ignore();
        return;
    }

    QPointF mousePos = event->position();

    // 2) Переводим её в "координаты карты" (до изменения масштаба)
    QPointF beforeScaleMapPoint = widgetToMap(mousePos);

    // Определяем направление прокрутки
    QPoint numDegrees = event->angleDelta() / 8;
    if(numDegrees.y() == 0) {
        event->ignore();
        return;
    }

    double factor = 1.15;
    if(numDegrees.y() > 0) {
        // Zoom in
        m_scaleFactor *= factor;
    }
    else {
        // Zoom out
        m_scaleFactor /= factor;
    }

    // Ограничиваем масштабирование
    m_scaleFactor = std::clamp(m_scaleFactor, m_minScale, m_maxScale);
    QPointF afterScaleScreenPoint = mapToWidget(beforeScaleMapPoint);
    QPointF delta = mousePos - afterScaleScreenPoint;
    m_offset += delta.toPoint();

    update();
}

void MapWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_showZoneNames) {
        for (const auto &hit : labelHits_) {
            if (!hit.box.contains(event->localPos())) continue;
            m_panning = false;
            setCursor(Qt::ArrowCursor);
            event->accept();
            emit zoneDoubleClicked(hit.id, hit.name);
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void MapWidget::mousePressEvent(QMouseEvent* event)
{
    if(!m_mapImage.isNull()) {
        // Панорамирование
        if(event->button() == Qt::LeftButton) {
            m_panning = true;
            m_lastMousePos = event->pos();
            setCursor(Qt::ClosedHandCursor);
        }

        // Если нажата правая кнопка — добавляем цель
        if(event->button() == Qt::RightButton && m_goalsWorld) {
            const QPointF worldPoint = widgetToWorld(event->localPos());
            int goalIndex;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_goalsWorld->push_back(worldPoint);
                goalIndex = static_cast<int>(m_goalsWorld->size());
            }
            emit goalAdded(worldPoint, goalIndex);
            update();
        }
    }
}

void MapWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_mapImage.isNull()) return;
    // панорамирование при зажатой левой кнопке
    if(m_panning) {
        QPoint delta = event->pos() - m_lastMousePos;
        m_lastMousePos = event->pos();
        m_offset += delta;
        update();
    }

    // Получаем координаты в системе ROS:
    QPointF worldPt = widgetToWorld(event->pos());
    double rosX = worldPt.x();
    double rosY = worldPt.y();

    emit mouseMoved(rosX, rosY); // Посылаем сигнал
}

void MapWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if(event->button() == Qt::LeftButton && m_panning) {
        m_panning = false;
        setCursor(Qt::ArrowCursor);
    }
}

void MapWidget::updateScaleOnResize(int widgetWidth, int widgetHeight)
{
    if(m_mapImage.isNull()) {
        return;
    }

    double scaleX = static_cast<double>(widgetWidth) / m_mapImage.width();
    double scaleY = static_cast<double>(widgetHeight) / m_mapImage.height();

    // Выбираем минимальный масштаб, чтобы вся карта помещалась
    m_scaleFactor = std::min(scaleX, scaleY);

    // Ограничиваем масштабирование
    m_scaleFactor = std::clamp(m_scaleFactor, m_minScale, m_maxScale);

    // Центрируем карту
    double scaledWidth = m_mapImage.width() * m_scaleFactor;
    double scaledHeight = m_mapImage.height() * m_scaleFactor;

    m_offset = QPoint(static_cast<int>((widgetWidth - scaledWidth) / 2),
                      static_cast<int>((widgetHeight - scaledHeight) / 2));
}
