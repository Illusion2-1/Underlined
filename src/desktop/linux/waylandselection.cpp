#include "desktop/desktop.h"
#include "core/log.h"
#include "ext-data-control-v1.h"
#include "wlr-layer-shell-unstable-v1.h"
#include <QPainter>
#include <QSocketNotifier>
#include <QTemporaryFile>
#include <QTimer>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-client.h>

namespace {
using Offer = ext_data_control_offer_v1;
using Device = ext_data_control_device_v1;
using Layer = zwlr_layer_surface_v1;

// A one-shot connection scoped to the user's request. It never requests keyboard
// focus or clipboard data. PRIMARY belongs to the application doing the selection.
class Selection final : public QObject
{
public:
    Selection(QObject *parent, QScreen *screen, Desktop::SelectionCallback callback)
        : QObject(parent), screen(screen), done(std::move(callback)) {}

    ~Selection() override
    {
        if (fd >= 0)
            close(fd);
        if (primary) ext_data_control_offer_v1_destroy(primary);
        if (device) ext_data_control_device_v1_destroy(device);
        if (layer) zwlr_layer_surface_v1_destroy(layer);
        if (surface) wl_surface_destroy(surface);
        if (pointer) wl_pointer_destroy(pointer);
        if (manager) ext_data_control_manager_v1_destroy(manager);
        if (shell) zwlr_layer_shell_v1_destroy(shell);
        if (shm) wl_shm_destroy(shm);
        if (compositor) wl_compositor_destroy(compositor);
        if (seat) wl_seat_destroy(seat);
        for (auto *output : outputs)
            wl_output_destroy(output);
        if (display) wl_display_disconnect(display);
    }

    bool start()
    {
        display = wl_display_connect(nullptr);
        if (!display) {
            Log::write(Log::Debug, "wayland.selection_unavailable", {{"reason", "connection_failed"}});
            return false;
        }
        auto *registry = wl_display_get_registry(display);
        static const wl_registry_listener globals{global, [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &globals, this);
        const bool ready = wl_display_roundtrip(display) >= 0;
        wl_registry_destroy(registry);
        if (!ready || !manager || !shell || !compositor || !shm || !seat) {
            Log::write(Log::Debug, "wayland.selection_unavailable",
                       {{"reason", "registry"}, {"ready", ready}, {"data_control", bool(manager)},
                        {"layer_shell", bool(shell)}, {"compositor", bool(compositor)},
                        {"shared_memory", bool(shm)}, {"seat", bool(seat)}});
            return false;
        }

        device = ext_data_control_manager_v1_get_data_device(manager, seat);
        static const ext_data_control_device_v1_listener events{
            offered,
            [](void *, Device *, Offer *offer) { if (offer) ext_data_control_offer_v1_destroy(offer); },
            [](void *data, Device *) { static_cast<Selection *>(data)->fail(); },
            changed
        };
        ext_data_control_device_v1_add_listener(device, &events, this);
        // Discard the initial selection even when the server sends no initial event.
        if (wl_display_roundtrip(display) < 0 || !hasPointer || (!target && outputs.size() > 1)) {
            Log::write(Log::Debug, "wayland.selection_unavailable", {{"reason", "input_setup"},
                       {"pointer", hasPointer}, {"target_found", bool(target)}, {"outputs", int(outputs.size())}});
            return false;
        }

        pointer = wl_seat_get_pointer(seat);
        static const wl_pointer_listener mouse{
            [](void *data, wl_pointer *, uint32_t, wl_surface *, wl_fixed_t x, wl_fixed_t y) {
                static_cast<Selection *>(data)->released({wl_fixed_to_int(x), wl_fixed_to_int(y)});
            },
            [](void *, wl_pointer *, uint32_t, wl_surface *) {},
            [](void *, wl_pointer *, uint32_t, wl_fixed_t, wl_fixed_t) {},
            [](void *, wl_pointer *, uint32_t, uint32_t, uint32_t, uint32_t) {},
            [](void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {}
        };
        wl_pointer_add_listener(pointer, &mouse, this);
        mapLayer(false);
        auto *eventsReady = new QSocketNotifier(wl_display_get_fd(display), QSocketNotifier::Read, this);
        connect(eventsReady, &QSocketNotifier::activated, this, [this, eventsReady] {
            if (wl_display_dispatch(display) < 0) {
                eventsReady->setEnabled(false);
                fail();
            }
            wl_display_flush(display);
        });
        return true;
    }

private:
    void mapLayer(bool probe)
    {
        // KWin may not update focus after a region change until the next motion.
        // Map a fresh surface to get the release point even if the mouse stops.
        if (layer) zwlr_layer_surface_v1_destroy(layer);
        if (surface) wl_surface_destroy(surface);
        probing = probe;
        surface = wl_compositor_create_surface(compositor);
        layer = zwlr_layer_shell_v1_get_layer_surface(shell, surface, target,
                    ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "underlined-selection");
        static const zwlr_layer_surface_v1_listener layers{
            [](void *data, Layer *layer, uint32_t serial, uint32_t width, uint32_t height) {
                zwlr_layer_surface_v1_ack_configure(layer, serial);
                if (!static_cast<Selection *>(data)->paint(width, height))
                    static_cast<Selection *>(data)->fail();
            },
            [](void *data, Layer *) { static_cast<Selection *>(data)->fail(); }
        };
        zwlr_layer_surface_v1_add_listener(layer, &layers, this);
        zwlr_layer_surface_v1_set_anchor(layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_exclusive_zone(layer, -1);
        if (!probing) {
            auto *empty = wl_compositor_create_region(compositor);
            wl_surface_set_input_region(surface, empty);
            wl_region_destroy(empty);
        }
        wl_surface_commit(surface);
        wl_display_flush(display);
    }

    static void global(void *data, wl_registry *registry, uint32_t id, const char *name, uint32_t version)
    {
        auto *self = static_cast<Selection *>(data);
        const auto bind = [&](auto *&object, const wl_interface &iface, uint32_t minVersion) {
            if (!object && version >= minVersion && !strcmp(name, iface.name))
                object = static_cast<std::remove_reference_t<decltype(object)>>(
                    wl_registry_bind(registry, id, &iface, minVersion));
        };
        bind(self->compositor, wl_compositor_interface, 1);
        bind(self->shm, wl_shm_interface, 1);
        bind(self->manager, ext_data_control_manager_v1_interface, 1);
        bind(self->shell, zwlr_layer_shell_v1_interface, 3);
        if (!strcmp(name, "wl_seat") && !self->seat) {
            // Version 1 provides all required pointer events, without frame events.
            bind(self->seat, wl_seat_interface, 1);
            static const wl_seat_listener listener{
                [](void *data, wl_seat *, uint32_t caps) {
                    static_cast<Selection *>(data)->hasPointer = caps & WL_SEAT_CAPABILITY_POINTER;
                }
            };
            wl_seat_add_listener(self->seat, &listener, self);
        }
        if (!strcmp(name, "wl_output") && version >= 4) {
            wl_output *output = nullptr;
            bind(output, wl_output_interface, 4);
            static const wl_output_listener names{
                [](void *, wl_output *, int, int, int, int, int, const char *, const char *, int) {},
                [](void *, wl_output *, uint32_t, int, int, int) {},
                [](void *, wl_output *) {}, [](void *, wl_output *, int) {},
                [](void *data, wl_output *output, const char *name) {
                    auto *self = static_cast<Selection *>(data);
                    if (self->screen->name() == QString::fromUtf8(name))
                        self->target = output;
                },
                [](void *, wl_output *, const char *) {}
            };
            wl_output_add_listener(output, &names, self);
            self->outputs.append(output);
        }
    }

    bool paint(int width, int height)
    {
        if (width <= 0 || height <= 0 || qint64(width) * height > 32000000)
            return false;
        const int size = width * height * 4;
        QTemporaryFile file;
        if (!file.open() || !file.resize(size))
            return false;
        auto *pixels = file.map(0, size);
        if (!pixels)
            return false;
        QImage image(pixels, width, height, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        auto font = p.font();
        font.setPixelSize(15);
        p.setFont(font);
        const QString text = qtTrId("selection.native");
        const int span = p.fontMetrics().horizontalAdvance(text) + 44;
        const QRect box((width - span) / 2, 36, span, 44);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(24, 35, 63, 238));
        p.drawRoundedRect(box, 14, 14);
        p.setPen(Qt::white);
        p.drawText(box, Qt::AlignCenter, text);
        p.end();
        auto *pool = wl_shm_create_pool(shm, file.handle(), size);
        auto *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, WL_SHM_FORMAT_ARGB8888);
        wl_surface_attach(surface, buffer, 0, 0);
        wl_surface_damage(surface, 0, 0, width, height);
        wl_surface_commit(surface);
        wl_buffer_destroy(buffer);
        wl_shm_pool_destroy(pool);
        return true;
    }

    static void offered(void *data, Device *, Offer *offer)
    {
        auto *self = static_cast<Selection *>(data);
        self->offeredType.clear();
        static const ext_data_control_offer_v1_listener mime{
            [](void *data, Offer *, const char *value) {
                auto &type = static_cast<Selection *>(data)->offeredType;
                const auto lower = QByteArray(value).toLower();
                if (lower == "text/plain;charset=utf-8" || (lower == "text/plain" && type.isEmpty()))
                    type = value;
            }
        };
        ext_data_control_offer_v1_add_listener(offer, &mime, self);
    }

    static void changed(void *data, Device *, Offer *offer)
    {
        auto *self = static_cast<Selection *>(data);
        if (self->primary)
            ext_data_control_offer_v1_destroy(self->primary);
        self->primary = offer;
        self->type = self->offeredType;
        const bool probe = offer && !self->type.isEmpty();
        // The source application retains the implicit Wayland pointer grab
        // during the drag. Only after release can our surface receive enter.
        if (self->surface && !self->entered && self->probing != probe)
            self->mapLayer(probe);
    }

    void released(QPoint point)
    {
        if (entered || !primary || type.isEmpty())
            return;
        entered = true;
        anchor = screen->geometry().topLeft() + point;
        zwlr_layer_surface_v1_destroy(std::exchange(layer, nullptr));
        wl_surface_destroy(std::exchange(surface, nullptr));
        QTimer::singleShot(65, this, [this] { receive(); });
    }

    void receive()
    {
        int pipeEnds[2];
        if (!primary || type.isEmpty() || pipe2(pipeEnds, O_CLOEXEC) != 0)
            return fail();
        fd = pipeEnds[0];
        ext_data_control_offer_v1_receive(primary, type.constData(), pipeEnds[1]);
        close(pipeEnds[1]);
        wl_display_flush(display);
        auto *ready = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(ready, &QSocketNotifier::activated, this, [this, ready] {
            char buffer[4096];
            const auto n = ::read(fd, buffer, sizeof(buffer));
            if (n > 0) {
                // The producer is another process and may never close its pipe.
                if (bytes.size() + n > 32 * 1024 * 1024)
                    return finish(tl::make_unexpected(qtTrId("error.length")));
                bytes.append(buffer, n);
                return;
            }
            ready->setEnabled(false);
            if (n < 0 || bytes.isEmpty())
                return fail();
            finish(QString::fromUtf8(bytes));
        });
    }

    void fail() { finish(tl::make_unexpected(qtTrId("error.accessibility"))); }
    void finish(TextResult result)
    {
        if (auto callback = std::exchange(done, {}))
            callback(entered ? anchor : screen->geometry().center(), std::move(result));
    }

    QScreen *screen;
    Desktop::SelectionCallback done;
    wl_display *display = nullptr;
    wl_compositor *compositor = nullptr;
    wl_seat *seat = nullptr;
    wl_pointer *pointer = nullptr;
    wl_shm *shm = nullptr;
    wl_surface *surface = nullptr;
    QList<wl_output *> outputs;
    wl_output *target = nullptr;
    ext_data_control_manager_v1 *manager = nullptr;
    Device *device = nullptr;
    Offer *primary = nullptr;
    zwlr_layer_shell_v1 *shell = nullptr;
    Layer *layer = nullptr;
    bool hasPointer = false;
    bool entered = false;
    bool probing = false;
    int fd = -1;
    QPoint anchor;
    QByteArray bytes, type, offeredType;
};
}

bool watchWaylandSelection(QObject *parent, QScreen *screen, Desktop::SelectionCallback done)
{
    auto *selection = new Selection(parent, screen, std::move(done));
    if (selection->start())
        return true;
    delete selection;
    return false;
}
