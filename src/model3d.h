// Miniatury i podgląd modeli 3D (STL, OBJ, 3MF, PLY, OFF). Rysuje je procesor w wątkach w tle, więc działają też bez karty graficznej.
#pragma once
#include <QAbstractItemView>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace m3 {
struct V { float x, y, z; };
struct Mesh { std::vector<V> p, n, p1, n1; V size{}; bool mm = false; };   // p: po trzy wierzchołki na trójkąt, przesunięte tak, że środek bryły leży w (0, 0, 0); n: normalne ścian; p1, n1: rzadsza siatka do małych miniatur
using MeshP = std::shared_ptr<const Mesh>;
constexpr double Pitch = 24;
bool is(const QFileInfo &f);
MeshP load(const QString &path, const std::atomic<bool> &stop);   // z pamięcią kilku ostatnich modeli; można wołać z wielu wątków
QImage draw(const Mesh &m, int px, double yaw, double pitch = Pitch, double zoom = 1);

bool peekable(const QFileInfo &f);   // model albo obraz
// po chwili od najechania na plik jego obraz rośnie do pola 4 × 4 kafelki (nie więcej niż widok), a model powoli się w nim obraca; po zjechaniu maleje z powrotem
class Peek : public QObject {
public:
    Peek(QAbstractItemView *view, std::function<QString(const QModelIndex &)> path, std::function<QSize()> cell, std::function<bool()> on = {});
    ~Peek() override;
protected:
    bool eventFilter(QObject *, QEvent *e) override;
private:
    struct Box : QWidget { QPixmap pic; QString name; double k = 0; using QWidget::QWidget; void paintEvent(QPaintEvent *) override; };
    QAbstractItemView *v; std::function<QString(const QModelIndex &)> path; std::function<QSize()> cell; std::function<bool()> on; QString hot; QPersistentModelIndex hotIx; QPoint at{-1, -1}; QTimer wait, tick; QThreadPool pool; std::atomic<bool> stop{false};
    Box *box; QVariantAnimation grow; QRect from, to; MeshP mesh; int turn = 0, cost = 0, px = 0; bool busy = false, leaving = false; QElapsedTimer clock, sent;
    void look(); void open(); void step(); void close(bool now = false); void place(double k);
};
// większy podgląd: sam się obraca (po pół minuty staje, najechanie wznawia), można go przekręcić myszą i przybliżyć kółkiem
class View : public QWidget {
public:
    std::function<void()> ready; explicit View(QWidget *parent = nullptr); ~View() override;
    void show3d(const QString &path); void clear(); bool ok() const { return bool(mesh); } MeshP model() const { return mesh; }
protected:
    void paintEvent(QPaintEvent *) override; void mousePressEvent(QMouseEvent *) override; void mouseMoveEvent(QMouseEvent *) override; void mouseReleaseEvent(QMouseEvent *) override; void mouseDoubleClickEvent(QMouseEvent *) override; void wheelEvent(QWheelEvent *) override; void resizeEvent(QResizeEvent *) override; void showEvent(QShowEvent *) override; void hideEvent(QHideEvent *) override; void enterEvent(QEnterEvent *) override;
private:
    QString key; int turn = 0; MeshP mesh; QPixmap pic; double yaw = 0, pitch = Pitch, zoom = 1, speed = 0; bool busy = false, dirty = false, held = false; QPoint last; QElapsedTimer clock, sent, awake; int cost = 0; QTimer tick; QThreadPool pool; std::atomic<bool> stop{false};
    void step(); void reset();
};
// miniatury dla widoków, które nie mają własnych (pulpit, Eksplorator ReactOS)
class Stills : public QObject {
public:
    explicit Stills(std::function<void()> ready); ~Stills() override; QPixmap get(const QFileInfo &f, int z);
private:
    QHash<QString, QPixmap> have; QSet<QString> asked; QThreadPool pool; std::atomic<bool> stop{false}; std::function<void()> ready;
};
}
