#pragma once

#include <QQuickPaintedItem>
#include <QRectF>
#include <QVariantMap>

// Draw only the viewport, not the entire zoomed map texture.
class MapZoneLayer : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QRectF mapRect READ mapRect WRITE setMapRect NOTIFY mapRectChanged)
    Q_PROPERTY(QVariantMap layers READ layers WRITE setLayers NOTIFY layersChanged)
    Q_PROPERTY(bool showContours READ showContours WRITE setShowContours NOTIFY visibilityChanged)
    Q_PROPERTY(bool showFill READ showFill WRITE setShowFill NOTIFY visibilityChanged)
    Q_PROPERTY(bool showNames READ showNames WRITE setShowNames NOTIFY visibilityChanged)
    Q_PROPERTY(bool showPassages READ showPassages WRITE setShowPassages NOTIFY visibilityChanged)
public:
    explicit MapZoneLayer(QQuickItem *parent=nullptr);
    QRectF mapRect() const { return mapRect_; }
    QVariantMap layers() const { return layers_; }
    bool showContours() const { return contours_; }
    bool showFill() const { return fill_; }
    bool showNames() const { return names_; }
    bool showPassages() const { return passages_; }
    void setMapRect(const QRectF &rect);
    void setLayers(const QVariantMap &value);
    void setShowContours(bool on);
    void setShowFill(bool on);
    void setShowNames(bool on);
    void setShowPassages(bool on);
    void paint(QPainter *painter) override;

signals:
    void mapRectChanged();
    void layersChanged();
    void visibilityChanged();

private:
    void changeLayer(bool &current,bool wanted);
    QRectF mapRect_;
    QVariantMap layers_;
    bool contours_=true, fill_=true, names_=true, passages_=true;
};
