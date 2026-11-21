// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QSignalSpy>
#include <Pbox/Ui/AdminBoxModel.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/StorageTargetModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using Pbox::Testing::AdminRig;
using Pbox::Ui::StorageTargetModel;

namespace
{
QString textOf(const StorageTargetModel &model, int row, int role)
{
    return model.data(model.index(row), role).toString();
}

// A target saved in the box.
void saveTarget(AdminRig &f)
{
    auto &storage = *f.admin.box()->storage();
    storage.add();
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("https://nas/dav"), StorageTargetModel::UrlRole));
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("box"), StorageTargetModel::UserRole));
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("geheim"), StorageTargetModel::PasswordRole));
    f.admin.box()->storageSection()->apply();
    f.settle();
}
} // namespace

TEST_CASE("targets are saved once their page's section saves them and keep their ids from then on", "[admin][storage]")
{
    AdminRig f;
    saveTarget(f);
    REQUIRE(f.admin.box()->storageSection()->fieldProblems().isEmpty());
    REQUIRE(f.admin.fieldProblems().isEmpty());
    const auto saved = f.rig.controller.snapshot().box;
    REQUIRE(saved.storage.size() == 1);
    REQUIRE(saved.storage.front().id == "ziel-1");
    REQUIRE(saved.storage.front().webdav->password == "geheim");
    auto &storage = *f.admin.box()->storage();
    REQUIRE(storage.data(storage.index(0), StorageTargetModel::SavedRole).toBool());
}

TEST_CASE("a saved id cannot change", "[admin][storage]")
{
    AdminRig f;
    saveTarget(f);
    auto &storage = *f.admin.box()->storage();
    REQUIRE_FALSE(storage.setData(storage.index(0), QStringLiteral("anders"), StorageTargetModel::TargetIdRole));
    REQUIRE(textOf(storage, 0, StorageTargetModel::TargetIdRole) == QStringLiteral("ziel-1"));
    // What it connects with may change.
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("anna"), StorageTargetModel::UserRole));
    REQUIRE(storage.targets().front().webdav->user == "anna");
}

TEST_CASE("a new target gets the next free id and may be renamed until it is saved", "[admin][storage]")
{
    AdminRig f;
    saveTarget(f);
    auto &storage = *f.admin.box()->storage();
    storage.add();
    REQUIRE(textOf(storage, 1, StorageTargetModel::TargetIdRole) == QStringLiteral("ziel-2"));
    REQUIRE_FALSE(storage.data(storage.index(1), StorageTargetModel::SavedRole).toBool());
    REQUIRE(storage.setData(storage.index(1), QStringLiteral("nas"), StorageTargetModel::TargetIdRole));
    REQUIRE_FALSE(storage.setData(storage.index(1), QStringLiteral("ziel-1"), StorageTargetModel::TargetIdRole));
    REQUIRE_FALSE(storage.setData(storage.index(1), QString{}, StorageTargetModel::TargetIdRole));
    REQUIRE(textOf(storage, 1, StorageTargetModel::TargetIdRole) == QStringLiteral("nas"));
}

TEST_CASE("resend asks the controller for that target", "[admin][storage]")
{
    AdminRig f;
    saveTarget(f);
    auto &storage = *f.admin.box()->storage();
    storage.add();
    storage.resend(0);
    REQUIRE(f.rig.fakes.resent == std::vector<std::string>{"ziel-1"});
    // A target that is not saved yet has no queue to add to.
    storage.resend(1);
    storage.resend(7);
    REQUIRE(f.rig.fakes.resent == std::vector<std::string>{"ziel-1"});
}

TEST_CASE("a certificate is kept in the draft and can be taken back", "[admin][storage]")
{
    AdminRig f;
    auto &storage = *f.admin.box()->storage();
    storage.add();
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("certificates/nas.pem"), StorageTargetModel::CaFileRole));
    REQUIRE(storage.targets().front().webdav->ca_file == std::filesystem::path{"certificates/nas.pem"});
    REQUIRE(textOf(storage, 0, StorageTargetModel::CaFileRole) == QStringLiteral("certificates/nas.pem"));
    REQUIRE(storage.setData(storage.index(0), QString{}, StorageTargetModel::CaFileRole));
    REQUIRE_FALSE(storage.targets().front().webdav->ca_file.has_value());
}

TEST_CASE("a target's problem goes with its row", "[admin][storage]")
{
    AdminRig f;
    auto &storage = *f.admin.box()->storage();
    storage.add();
    auto &section = *f.admin.box()->storageSection();
    section.apply();
    f.settle();
    const auto field = QStringLiteral("storage[0].webdav.url");
    REQUIRE(section.fieldProblems().contains(field));
    storage.remove(0);
    REQUIRE_FALSE(section.fieldProblems().contains(field));
}

TEST_CASE("the password never shows as the row's text or in a problem", "[admin][storage]")
{
    AdminRig f;
    auto &storage = *f.admin.box()->storage();
    storage.add();
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("ftp://anna:geheim@nas"), StorageTargetModel::UrlRole));
    REQUIRE(storage.setData(storage.index(0), QStringLiteral("geheim"), StorageTargetModel::PasswordRole));
    REQUIRE_FALSE(storage.data(storage.index(0), Qt::DisplayRole).toString().contains(QStringLiteral("geheim")));
    f.admin.box()->storageSection()->apply();
    f.settle();
    const auto problems = f.admin.box()->storageSection()->fieldProblems();
    REQUIRE_FALSE(problems.isEmpty());
    for (const auto &problem : problems)
    {
        REQUIRE_FALSE(problem.toString().contains(QStringLiteral("geheim")));
    }
}

TEST_CASE("the status gives each target's waiting photos by id", "[admin][storage]")
{
    Pbox::Ui::DeviceStatusModel status;
    const QSignalSpy changed{&status, &Pbox::Ui::DeviceStatusModel::targetWaitingChanged};
    status.setRows({{.name = "printer", .kind = Pbox::DeviceKind::Printer, .waiting = 9},
                    {.name = "nas", .kind = Pbox::DeviceKind::StorageTarget, .waiting = 2}});
    REQUIRE(changed.count() == 1);
    REQUIRE(status.targetWaiting().size() == 1);
    REQUIRE(status.targetWaiting().value(QStringLiteral("nas")).toInt() == 2);
    status.setRows({{.name = "printer", .kind = Pbox::DeviceKind::Printer, .waiting = 9},
                    {.name = "nas", .kind = Pbox::DeviceKind::StorageTarget, .waiting = 2}});
    REQUIRE(changed.count() == 1);
    // One that could not be built has no queue here.
    status.setRows({{.name = "nas", .kind = Pbox::DeviceKind::StorageTarget, .health = Pbox::DeviceHealth::Error}});
    REQUIRE(status.targetWaiting().isEmpty());
}
