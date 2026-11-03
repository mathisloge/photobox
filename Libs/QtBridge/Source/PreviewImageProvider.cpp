// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/PreviewImageProvider.hpp"
#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

namespace Pbox::Ui
{
namespace
{
constexpr std::size_t kKeptPreviews{12};

// The QImage takes the buffer over and frees it when Qt's last copy of the
// image goes away, so pixels are never copied.
QImage adopt(PixelBuffer image)
{
    auto owned = std::make_unique<PixelBuffer>(std::move(image));
    const auto size = owned->size();
    QImage adopted{
        owned->rgba().data(),
        size.width,
        size.height,
        static_cast<qsizetype>(size.width) * 4,
        QImage::Format_RGBA8888,
        [](void *buffer) { delete static_cast<PixelBuffer *>(buffer); }, // NOLINT(cppcoreguidelines-owning-memory)
        owned.get()};
    // Qt only calls the cleanup function for an image it actually built, so
    // the buffer changes hands only then.
    if (not adopted.isNull())
    {
        static_cast<void>(owned.release());
    }
    return adopted;
}
} // namespace

PreviewImageProvider::PreviewImageProvider()
    : QQuickImageProvider{QQuickImageProvider::Image}
{}

void PreviewImageProvider::store(std::uint64_t id, PixelBuffer image)
{
    auto adopted = adopt(std::move(image));
    const std::scoped_lock lock{mutex_};
    images_.insert_or_assign(id, std::move(adopted));
    for (auto it = images_.begin(); images_.size() > kKeptPreviews and it != images_.end();)
    {
        it = std::ranges::contains(table_, it->first) ? std::next(it) : images_.erase(it);
    }
}

void PreviewImageProvider::keepForTable(std::vector<std::uint64_t> ids)
{
    const std::scoped_lock lock{mutex_};
    table_ = std::move(ids);
}

QImage PreviewImageProvider::requestImage(const QString &id, QSize *size, const QSize &requested_size)
{
    bool valid{false};
    const auto key = id.toULongLong(&valid);
    QImage image;
    if (valid)
    {
        const std::scoped_lock lock{mutex_};
        if (const auto it = images_.find(key); it != images_.end())
        {
            image = it->second;
        }
    }
    if (size != nullptr)
    {
        *size = image.size();
    }
    if (requested_size.isEmpty())
    {
        return image;
    }
    // Small photos on the screen need no full-size texture. Covering the place keeps a cropped photo sharp.
    if (const auto covering = image.size().scaled(requested_size, Qt::KeepAspectRatioByExpanding);
        covering.width() < image.width())
    {
        return image.scaled(covering, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}
} // namespace Pbox::Ui
