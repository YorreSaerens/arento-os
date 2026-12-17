#include "acrylic.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QImage>
#include <QWidget>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QtMath>
#include <QRegion>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#undef None
#undef Bool
#undef Status

namespace {

struct BackdropCache {
    QPixmap blurredBase;
    QPixmap micaLight;
    QPixmap micaDark;
    QPixmap micaAltLight;
    QPixmap micaAltDark;
    QPixmap liveRegionBlurred;
    QRect liveRegionRect;
    bool gpuUsed = false;
};

BackdropCache &cache()
{
    static BackdropCache c;
    static bool cleanupRegistered = false;
    if (!cleanupRegistered) {
        cleanupRegistered = true;
        qAddPostRoutine([] {
            BackdropCache &bc = cache();
            bc.blurredBase = QPixmap();
            bc.micaLight = QPixmap();
            bc.micaDark = QPixmap();
            bc.micaAltLight = QPixmap();
            bc.micaAltDark = QPixmap();
            bc.liveRegionBlurred = QPixmap();
        });
    }
    return c;
}

const char *kVertexShaderSrc = R"GLSL(
#version 120
attribute vec2 a_pos;
attribute vec2 a_uv;
varying vec2 v_uv;
void main() {
    v_uv = a_uv;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
)GLSL";

const char *kMicaFragmentShaderSrc = R"GLSL(
#version 120
uniform sampler2D u_wallpaper;
uniform vec2 u_texelSize;
uniform vec3 u_tintColor;
uniform float u_tintOpacity;
uniform float u_saturation;
uniform float u_noiseStrength;
uniform float u_blurRadius;
varying vec2 v_uv;

float hashNoise(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z) - 0.5;
}

void main() {
    // 13-tap dual-ring Kawase/Gaussian wallpaper sample
    vec2 r1 = u_texelSize * u_blurRadius;
    vec2 r2 = u_texelSize * (u_blurRadius * 2.1);

    vec3 col = texture2D(u_wallpaper, v_uv).rgb * 0.22;
    col += texture2D(u_wallpaper, v_uv + vec2( r1.x,  0.0 )).rgb * 0.09;
    col += texture2D(u_wallpaper, v_uv + vec2(-r1.x,  0.0 )).rgb * 0.09;
    col += texture2D(u_wallpaper, v_uv + vec2( 0.0 ,  r1.y)).rgb * 0.09;
    col += texture2D(u_wallpaper, v_uv + vec2( 0.0 , -r1.y)).rgb * 0.09;
    col += texture2D(u_wallpaper, v_uv + vec2( r1.x,  r1.y)).rgb * 0.065;
    col += texture2D(u_wallpaper, v_uv + vec2(-r1.x,  r1.y)).rgb * 0.065;
    col += texture2D(u_wallpaper, v_uv + vec2( r1.x, -r1.y)).rgb * 0.065;
    col += texture2D(u_wallpaper, v_uv + vec2(-r1.x, -r1.y)).rgb * 0.065;
    col += texture2D(u_wallpaper, v_uv + vec2( r2.x,  r2.y)).rgb * 0.04;
    col += texture2D(u_wallpaper, v_uv + vec2(-r2.x,  r2.y)).rgb * 0.04;
    col += texture2D(u_wallpaper, v_uv + vec2( r2.x, -r2.y)).rgb * 0.04;
    col += texture2D(u_wallpaper, v_uv + vec2(-r2.x, -r2.y)).rgb * 0.04;

    // Subtle Fluent saturation boost before luminosity tint blend
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, u_saturation);

    // Blend with Mica / Mica Alt tint layer
    vec3 outRgb = mix(col, u_tintColor, u_tintOpacity);

    // Fine GPU procedural micro-noise grain to eliminate banding
    float grain = hashNoise(gl_FragCoord.xy) * u_noiseStrength;
    outRgb = clamp(outRgb + vec3(grain), 0.0, 1.0);

    gl_FragColor = vec4(outRgb, 1.0);
}
)GLSL";

QPixmap buildNoiseTile(int alpha = 6)
{
    static QPixmap tileLight;
    static QPixmap tileMicro;
    static bool cleanupRegistered = false;
    if (!cleanupRegistered) {
        cleanupRegistered = true;
        qAddPostRoutine([] {
            tileLight = QPixmap();
            tileMicro = QPixmap();
        });
    }
    QPixmap &target = (alpha >= 6) ? tileLight : tileMicro;
    if (!target.isNull())
        return target;
    constexpr int N = 96;
    QImage img(N, N, QImage::Format_ARGB32);
    quint32 seed = 0xA2E7011u + static_cast<quint32>(alpha * 97);
    for (int y = 0; y < N; ++y) {
        auto *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < N; ++x) {
            seed = seed * 1664525u + 1013904223u;
            const int v = static_cast<int>((seed >> 24) & 0xFF);
            row[x] = qRgba(v, v, v, alpha);
        }
    }
    target = QPixmap::fromImage(img);
    return target;
}

// Fast 3-pass separable box blur on a downscaled image approximates Gaussian blur smoothly in < 8ms
QImage fastGaussianBlur(QImage img, int radius)
{
    img = img.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    if (w < 2 || h < 2 || radius < 1)
        return img;

    QImage tmp(w, h, QImage::Format_ARGB32);
    const int div = radius * 2 + 1;

    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            const auto *src = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            auto *dst = reinterpret_cast<QRgb *>(tmp.scanLine(y));
            int rSum = 0, gSum = 0, bSum = 0;
            for (int i = -radius; i <= radius; ++i) {
                const QRgb c = src[qBound(0, i, w - 1)];
                rSum += qRed(c); gSum += qGreen(c); bSum += qBlue(c);
            }
            for (int x = 0; x < w; ++x) {
                dst[x] = qRgb(rSum / div, gSum / div, bSum / div);
                const QRgb outC = src[qBound(0, x - radius, w - 1)];
                const QRgb inC = src[qBound(0, x + radius + 1, w - 1)];
                rSum += qRed(inC) - qRed(outC);
                gSum += qGreen(inC) - qGreen(outC);
                bSum += qBlue(inC) - qBlue(outC);
            }
        }
        for (int x = 0; x < w; ++x) {
            int rSum = 0, gSum = 0, bSum = 0;
            for (int i = -radius; i <= radius; ++i) {
                const QRgb c = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, i, h - 1)))[x];
                rSum += qRed(c); gSum += qGreen(c); bSum += qBlue(c);
            }
            for (int y = 0; y < h; ++y) {
                reinterpret_cast<QRgb *>(img.scanLine(y))[x] = qRgb(rSum / div, gSum / div, bSum / div);
                const QRgb outC = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, y - radius, h - 1)))[x];
                const QRgb inC = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, y + radius + 1, h - 1)))[x];
                rSum += qRed(inC) - qRed(outC);
                gSum += qGreen(inC) - qGreen(outC);
                bSum += qBlue(inC) - qBlue(outC);
            }
        }
    }
    return img;
}

// CPU parity implementation of the Mica / Mica Alt shader (used when offscreen / no GL context)
QImage renderMicaCpu(const QImage &blurred, const QColor &tintColor,
                     float tintOpacity, float saturation, float noiseStrength)
{
    QImage out(blurred.size(), QImage::Format_ARGB32);
    const int w = blurred.width();
    const int h = blurred.height();
    const float tr = tintColor.redF();
    const float tg = tintColor.greenF();
    const float tb = tintColor.blueF();
    quint32 seed = 0x51A7F31u;

    for (int y = 0; y < h; ++y) {
        const auto *src = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        auto *dst = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb c = src[x];
            float r = qRed(c) / 255.0f;
            float g = qGreen(c) / 255.0f;
            float b = qBlue(c) / 255.0f;
            const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            r = luma + (r - luma) * saturation;
            g = luma + (g - luma) * saturation;
            b = luma + (b - luma) * saturation;

            r = r * (1.0f - tintOpacity) + tr * tintOpacity;
            g = g * (1.0f - tintOpacity) + tg * tintOpacity;
            b = b * (1.0f - tintOpacity) + tb * tintOpacity;

            seed = seed * 1664525u + 1013904223u;
            const float grain = (static_cast<float>((seed >> 24) & 0xFF) / 255.0f - 0.5f) * noiseStrength;
            const int ri = qBound(0, qRound((r + grain) * 255.0f), 255);
            const int gi = qBound(0, qRound((g + grain) * 255.0f), 255);
            const int bi = qBound(0, qRound((b + grain) * 255.0f), 255);
            dst[x] = qRgb(ri, gi, bi);
        }
    }
    return out;
}

// GPU OpenGL GLSL fragment-shader pass for Mica / Mica Alt wallpaper sampling + procedural noise
bool renderAllMicaPassesGpu(const QImage &blurredSmall, const QSize &desktopSize, BackdropCache &out)
{
    const QString plat = QGuiApplication::platformName().toLower();
    if (plat == "offscreen" || plat == "minimal")
        return false;

    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(2, 1);

    QOffscreenSurface surface;
    surface.setFormat(fmt);
    surface.create();
    if (!surface.isValid())
        return false;

    QOpenGLContext ctx;
    ctx.setFormat(fmt);
    if (!ctx.create() || !ctx.makeCurrent(&surface))
        return false;

    QOpenGLFunctions *gl = ctx.functions();
    if (!gl) {
        ctx.doneCurrent();
        return false;
    }

    QOpenGLShaderProgram prog;
    if (!prog.addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShaderSrc) ||
        !prog.addShaderFromSourceCode(QOpenGLShader::Fragment, kMicaFragmentShaderSrc) ||
        !prog.link()) {
        ctx.doneCurrent();
        return false;
    }

    const QImage rgba = blurredSmall.convertToFormat(QImage::Format_RGBA8888);
    const int tw = rgba.width();
    const int th = rgba.height();

    GLuint texId = 0;
    gl->glGenTextures(1, &texId);
    gl->glBindTexture(GL_TEXTURE_2D, texId);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.constBits());

    QOpenGLFramebufferObject fbo(tw, th);
    if (!fbo.isValid()) {
        gl->glDeleteTextures(1, &texId);
        ctx.doneCurrent();
        return false;
    }

    static const GLfloat kQuadVerts[] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
         1.0f,  1.0f, 1.0f, 1.0f
    };

    auto runPass = [&](const QColor &tint, float tintOpacity, float sat, float noise, float radius) -> QPixmap {
        fbo.bind();
        gl->glViewport(0, 0, tw, th);
        prog.bind();
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, texId);
        prog.setUniformValue("u_wallpaper", 0);
        prog.setUniformValue("u_texelSize", QVector2D(1.0f / float(tw), 1.0f / float(th)));
        prog.setUniformValue("u_tintColor", QVector3D(float(tint.redF()), float(tint.greenF()), float(tint.blueF())));
        prog.setUniformValue("u_tintOpacity", tintOpacity);
        prog.setUniformValue("u_saturation", sat);
        prog.setUniformValue("u_noiseStrength", noise);
        prog.setUniformValue("u_blurRadius", radius);

        const int posLoc = prog.attributeLocation("a_pos");
        const int uvLoc = prog.attributeLocation("a_uv");
        prog.enableAttributeArray(posLoc);
        prog.enableAttributeArray(uvLoc);
        prog.setAttributeArray(posLoc, GL_FLOAT, kQuadVerts, 2, 4 * sizeof(GLfloat));
        prog.setAttributeArray(uvLoc, GL_FLOAT, kQuadVerts + 2, 2, 4 * sizeof(GLfloat));
        gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        prog.disableAttributeArray(posLoc);
        prog.disableAttributeArray(uvLoc);
        prog.release();
        fbo.release();

        // glTexImage2D uploaded row 0 at v=0 -> FBO y=-1, so row 0 in FBO is already top;
        // do not flip vertically a second time.
        const QImage rendered = fbo.toImage(false);
        return QPixmap::fromImage(rendered.scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    };

    // Neutral grey tints (Windows 11 Mica / Mica Alt are not blue-tinted)
    out.micaLight    = runPass(QColor(243, 243, 243), 0.82f, 1.25f, 0.018f, 2.2f);
    out.micaDark     = runPass(QColor(32, 32, 32),    0.88f, 1.20f, 0.016f, 2.2f);
    out.micaAltLight = runPass(QColor(232, 232, 232), 0.68f, 1.45f, 0.022f, 2.8f);
    out.micaAltDark  = runPass(QColor(24, 24, 24),    0.76f, 1.40f, 0.020f, 2.8f);

    gl->glDeleteTextures(1, &texId);
    ctx.doneCurrent();
    return true;
}

} // namespace

namespace Acrylic {

void updateBackdrop(const QPixmap &wallpaper, const QColor &bgColor, const QSize &desktopSize)
{
    if (desktopSize.width() < 16 || desktopSize.height() < 16)
        return;

    const QSize smallSize(qMax(64, desktopSize.width() / 4), qMax(64, desktopSize.height() / 4));
    QImage base(smallSize, QImage::Format_ARGB32);
    QPainter p(&base);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!wallpaper.isNull()) {
        QPixmap scaled = wallpaper.scaled(smallSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int sx = (scaled.width() - smallSize.width()) / 2;
        const int sy = (scaled.height() - smallSize.height()) / 2;
        p.drawPixmap(0, 0, scaled, sx, sy, smallSize.width(), smallSize.height());
    } else {
        QRadialGradient grad(smallSize.width() * 0.52, smallSize.height() * 0.45,
                             qMax(smallSize.width(), smallSize.height()) * 0.72);
        grad.setColorAt(0.0, bgColor.lighter(135));
        grad.setColorAt(0.55, bgColor);
        grad.setColorAt(1.0, bgColor.darker(155));
        p.fillRect(QRect(QPoint(0, 0), smallSize), grad);
    }
    p.end();

    QImage blurred = fastGaussianBlur(base, 7);
    auto &c = cache();
    c.blurredBase = QPixmap::fromImage(
        blurred.scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));

    // Try real OpenGL GPU fragment shader first; fall back seamlessly to CPU parity pipeline when headless
    c.gpuUsed = renderAllMicaPassesGpu(blurred, desktopSize, c);
    if (!c.gpuUsed) {
        c.micaLight = QPixmap::fromImage(
            renderMicaCpu(blurred, QColor(243, 243, 243), 0.82f, 1.25f, 0.018f)
                .scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        c.micaDark = QPixmap::fromImage(
            renderMicaCpu(blurred, QColor(32, 32, 32), 0.88f, 1.20f, 0.016f)
                .scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        c.micaAltLight = QPixmap::fromImage(
            renderMicaCpu(blurred, QColor(232, 232, 232), 0.68f, 1.45f, 0.022f)
                .scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        c.micaAltDark = QPixmap::fromImage(
            renderMicaCpu(blurred, QColor(24, 24, 24), 0.76f, 1.40f, 0.020f)
                .scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
}

bool hasBackdrop()
{
    return !cache().blurredBase.isNull();
}

void captureLiveRegion(QWidget *root, const QRect &regionInRoot)
{
    if (!root || !regionInRoot.isValid() || regionInRoot.width() < 8 || regionInRoot.height() < 8)
        return;
    const QRect bounded = regionInRoot.intersected(root->rect());
    if (!bounded.isValid())
        return;

    QPixmap snap(bounded.size());
    snap.fill(Qt::transparent);
    root->render(&snap, QPoint(0, 0), QRegion(bounded),
                 QWidget::DrawWindowBackground | QWidget::DrawChildren);

    const QSize smallSize(qMax(32, bounded.width() / 4), qMax(32, bounded.height() / 4));
    QImage small = snap.toImage().scaled(smallSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage blurred = fastGaussianBlur(small, 6);

    auto &c = cache();
    c.liveRegionRect = bounded;
    c.liveRegionBlurred = QPixmap::fromImage(
        blurred.scaled(bounded.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

void invalidateLiveRegion()
{
    auto &c = cache();
    c.liveRegionBlurred = QPixmap();
    c.liveRegionRect = QRect();
}

bool hasLiveRegion()
{
    return !cache().liveRegionBlurred.isNull();
}

bool enableCompositorBlur(QWidget *w, int radius)
{
    if (!w) return false;
    w->setProperty("_arento_acrylic_blur", true);
    w->setProperty("_arento_acrylic_radius", radius);

    const QString plat = QGuiApplication::platformName().toLower();
    if (plat != "xcb")
        return true; // Wayland / Offscreen handled by live backdrop capture + Qt translucent surface

    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy) return false;
    const Window xwin = static_cast<Window>(w->winId());
    if (!xwin) {
        XCloseDisplay(dpy);
        return false;
    }

    // 1. Mark window with _ARENTO_ACRYLIC_BLUR = 1 for picom GLX dual_kawase blur rules
    Atom arentoBlurAtom = XInternAtom(dpy, "_ARENTO_ACRYLIC_BLUR", False);
    unsigned long one = 1;
    XChangeProperty(dpy, xwin, arentoBlurAtom, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(&one), 1);

    // 2. Also publish standard _KDE_NET_WM_BLUR_BEHIND_REGION (x, y, w, h) in native pixels
    //    for KWin / picom compatibility on HiDPI displays.
    Atom kdeBlurAtom = XInternAtom(dpy, "_KDE_NET_WM_BLUR_BEHIND_REGION", False);
    const qreal dpr = qMax<qreal>(1.0, w->devicePixelRatioF());
    const int inset = qMax(0, qRound((radius / 4.0) * dpr));
    const int physW = qMax(1, qRound(w->width() * dpr) - inset * 2);
    const int physH = qMax(1, qRound(w->height() * dpr) - inset * 2);
    unsigned long regionRect[4] = {
        static_cast<unsigned long>(inset),
        static_cast<unsigned long>(inset),
        static_cast<unsigned long>(physW),
        static_cast<unsigned long>(physH)
    };
    XChangeProperty(dpy, xwin, kdeBlurAtom, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(regionRect), 4);

    XFlush(dpy);
    XCloseDisplay(dpy);
    return true;
}

bool isGpuShaderActive()
{
    return cache().gpuUsed;
}

QString micaFragmentShaderSource()
{
    return QString::fromLatin1(kMicaFragmentShaderSrc);
}

QColor flatFallbackColor(Material mat, bool dark)
{
    if (mat == Material::MicaAlt)
        return dark ? QColor(28, 28, 28) : QColor(232, 232, 232);
    return dark ? QColor(32, 32, 32) : QColor(243, 243, 243);
}

QColor flyoutTint(bool dark)
{
    // Windows 11 acrylic flyout tint: neutral #fcfcfc (light) / #2c2c2c (dark)
    return dark ? QColor(44, 44, 44) : QColor(252, 252, 252);
}

int flyoutTintAlpha(bool dark)
{
    // High tint opacity: Windows light flyouts read as almost opaque white-grey
    return dark ? 222 : 236;
}

void paintMaterial(QPainter &p, const QWidget *widget, const QRect &rect, const SurfaceOptions &opts)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (opts.opacity < 0.999)
        p.setOpacity(qBound<qreal>(0.0, opts.opacity, 1.0));

    QPainterPath clip;
    if (opts.radius > 0)
        clip.addRoundedRect(QRectF(rect), opts.radius, opts.radius);
    else
        clip.addRect(QRectF(rect));
    p.setClipPath(clip);

    const bool flattenToSolid = (opts.material == Material::Solid) ||
                                (!opts.active && (opts.material == Material::Mica || opts.material == Material::MicaAlt));

    if (flattenToSolid) {
        // Automatic focus-loss flattening (Windows 11 Mica/Mica Alt inactive behavior)
        p.fillRect(rect, flatFallbackColor(opts.material, opts.dark));
    } else {
        auto &c = cache();
        QPoint origin(0, 0);
        QPoint backdropOrigin(0, 0);
        QSize screenSize;
        if (widget) {
            origin = widget->isWindow()
                         ? widget->mapToGlobal(rect.topLeft())
                         : widget->mapTo(widget->window(), rect.topLeft());
            backdropOrigin = origin;
            if (widget->isWindow()) {
                QScreen *scr = widget->screen() ? widget->screen() : QGuiApplication::screenAt(origin);
                if (scr) {
                    backdropOrigin = origin - scr->geometry().topLeft();
                    screenSize = scr->geometry().size();
                }
            }
        }
        auto mapBackdropRect = [&](const QPixmap &pm) -> QRectF {
            if (!screenSize.isEmpty() && !pm.isNull() && pm.size() != screenSize) {
                const qreal sx = qreal(pm.width()) / qreal(screenSize.width());
                const qreal sy = qreal(pm.height()) / qreal(screenSize.height());
                return QRectF(backdropOrigin.x() * sx, backdropOrigin.y() * sy,
                              rect.width() * sx, rect.height() * sy);
            }
            return QRectF(backdropOrigin, rect.size());
        };

        if (opts.material == Material::Mica || opts.material == Material::MicaAlt) {
            const QPixmap &src = (opts.material == Material::MicaAlt)
                                     ? (opts.dark ? c.micaAltDark : c.micaAltLight)
                                     : (opts.dark ? c.micaDark : c.micaLight);
            if (!src.isNull()) {
                p.drawPixmap(QRectF(rect), src, mapBackdropRect(src));
            } else {
                p.fillRect(rect, flatFallbackColor(opts.material, opts.dark));
            }
            // Subtle micro-noise texture reinforcement
            p.drawTiledPixmap(rect, buildNoiseTile(4));
        } else {
            // Acrylic frosted glass — prefer live behind-popup Gaussian blur when available!
            const QRect targetInRoot(origin, rect.size());
            if (!c.liveRegionBlurred.isNull() && c.liveRegionRect.contains(targetInRoot)) {
                const QPoint localOff = origin - c.liveRegionRect.topLeft();
                p.drawPixmap(rect, c.liveRegionBlurred, QRect(localOff, rect.size()));
            } else if (!c.blurredBase.isNull()) {
                p.drawPixmap(QRectF(rect), c.blurredBase, mapBackdropRect(c.blurredBase));
            }
            const int tintAlpha = opts.tintAlpha >= 0 ? qBound(0, opts.tintAlpha, 255) : flyoutTintAlpha(opts.dark);
            QColor tint = flyoutTint(opts.dark);
            tint.setAlpha(tintAlpha);
            p.fillRect(rect, tint);
            p.drawTiledPixmap(rect, buildNoiseTile(6));
        }
    }

    // Crisp 1px inner Fluent glass / focus rim
    p.setClipping(false);
    const QColor border = opts.dark
                              ? QColor(255, 255, 255, opts.active ? 32 : 18)
                              : QColor(0, 0, 0, opts.active ? 16 : 12); // ~rgba(0,0,0,0.06) flyout stroke
    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    if (opts.radius > 0)
        p.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), opts.radius, opts.radius);
    else
        p.drawRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5));

    p.restore();
}

void paintSurface(QPainter &p, const QWidget *widget, const QRect &rect,
                  int radius, bool dark, bool mica)
{
    SurfaceOptions opts;
    opts.material = mica ? Material::Mica : Material::Acrylic;
    opts.radius = radius;
    opts.dark = dark;
    opts.active = true;
    paintMaterial(p, widget, rect, opts);
}

QColor micaTint(bool dark)
{
    const QPixmap &bg = cache().blurredBase;
    QColor base = dark ? QColor(30, 30, 30) : QColor(243, 243, 243);
    if (!bg.isNull()) {
        const QImage tiny = bg.toImage().scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QColor dom = tiny.pixelColor(0, 0);
        const qreal blend = dark ? 0.14 : 0.08;
        base = QColor(
            qRound(base.red()   * (1.0 - blend) + dom.red()   * blend),
            qRound(base.green() * (1.0 - blend) + dom.green() * blend),
            qRound(base.blue()  * (1.0 - blend) + dom.blue()  * blend)
        );
    }
    return base;
}

QColor micaAltTint(bool dark)
{
    const QPixmap &bg = cache().blurredBase;
    QColor base = dark ? QColor(22, 22, 22) : QColor(232, 232, 232);
    if (!bg.isNull()) {
        const QImage tiny = bg.toImage().scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QColor dom = tiny.pixelColor(0, 0);
        const qreal blend = dark ? 0.24 : 0.18;
        base = QColor(
            qRound(base.red()   * (1.0 - blend) + dom.red()   * blend),
            qRound(base.green() * (1.0 - blend) + dom.green() * blend),
            qRound(base.blue()  * (1.0 - blend) + dom.blue()  * blend)
        );
    }
    return base;
}

} // namespace Acrylic
