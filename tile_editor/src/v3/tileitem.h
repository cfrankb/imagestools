#ifndef TILEITEM_H
#define TILEITEM_H

#include <QGraphicsRectItem>
#include <QPixmap>
#include <QString>
#include <QRectF>

enum TileType {
    Background,
    Foreground,
    Solid,
    Deadly,
    Water,
    Sticky
};

const uint8_t GranualarUL=1; // TOP LEFT
const uint8_t GranualarUR=2; // TOP RIGHT
const uint8_t GranualarDL=4; // BOTTOM LEFT
const uint8_t GranualarDR=8; // BOTTOM RIGHT

// per-tile flag bits (serialized as the json field "flags")
const uint8_t TILE_FLAG_MANUAL = 0x1;       // was the standalone "manual" field
const uint8_t TILE_FLAG_PRESSURE_PAD = 0x2;
const uint8_t TILE_FLAG_FLIP_FLOP = 0x4;

struct TileFlagDef
{
    const char *name;
    uint8_t bit;
};

// Single source for the properties panel checkboxes and the
// Set Flag / Unset Flag context menus.
inline constexpr TileFlagDef kTileFlags[] = {
    {"Manual", TILE_FLAG_MANUAL},
    {"Pressure pad", TILE_FLAG_PRESSURE_PAD},
    {"Flip flop", TILE_FLAG_FLIP_FLOP},
};

class TileItem : public QGraphicsRectItem
{
public:
    enum
    {
        TypeRole = UserType + 1
    };

    TileItem(const QRectF &rect, const QPixmap &pix);

    void setTileType(int t);
    int tileType() const;

    void setNext(int n);
    int next() const;

    void setSpeed(double s);
    int speed() const;

    void setTag(const QString &tag);
    QString tag() const;

    void setWeight(const int w);
    int weight() const;

    void setTileFlags(uint8_t f);
    uint8_t tileFlags() const;

    void setBack(int b);
    int back() const;

    uint8_t granular() const;
    void setGranular(const uint8_t gr);

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget = nullptr) override;

private:
    QPixmap m_pix;
    uint8_t m_granular;
    int m_type;
    int m_next;
    int m_speed;
    QString m_tag;
    int m_weight = 1;
    uint8_t m_tileFlags = 0;
    int m_back = -1;
};

#endif // TILEITEM_H
