// Fallout 4 game support, plugin API v3: MO2's IPluginGame plus GMM's optional
// interfaces (uibase/gmm/), which MO2 ignores.

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QTextStream>

#include <uibase/executableinfo.h>
#include <uibase/gmm/game.h>
#include <uibase/gmm/saves.h>
#include <uibase/iplugingame.h>
#include <uibase/utility.h>

#include "Fallout4SaveGame.h"

#include <memory>

namespace {

using namespace MOBase;

const QString kFolder = QStringLiteral("Fallout4");

class Fallout4Save : public ISaveGame, public gmm::ISaveDetails {
public:
  explicit Fallout4Save(::gmm::gamebryo::SaveInfo info) : info_(std::move(info)) {}

  QString getFilepath() const override {
    return QString::fromStdString(info_.file_path.string());
  }
  QDateTime getCreationTime() const override {
    return QDateTime::fromSecsSinceEpoch(info_.creation_time);
  }
  QString getName() const override {
    return QStringLiteral("%1, #%2, Level %3, %4")
        .arg(QString::fromStdString(info_.pc_name))
        .arg(info_.save_number)
        .arg(info_.pc_level)
        .arg(QString::fromStdString(info_.pc_location));
  }
  QString getSaveGroupIdentifier() const override {
    return QString::fromStdString(info_.pc_name);
  }
  QStringList allFiles() const override {
    QStringList files{getFilepath()};
    const QFileInfo save(getFilepath());
    const QString cosave = save.dir().filePath(save.completeBaseName() + ".f4se");
    if (QFile::exists(cosave))
      files << cosave;
    return files;
  }

  gmm::SaveDetails details() const override {
    gmm::SaveDetails d;
    d.characterName = QString::fromStdString(info_.pc_name);
    d.level         = info_.pc_level;
    d.location      = QString::fromStdString(info_.pc_location);
    d.saveNumber    = info_.save_number;
    const auto list = [](const std::vector<std::string> &in) {
      QStringList out;
      for (const auto &s : in)
        out << QString::fromStdString(s);
      return out;
    };
    d.plugins       = list(info_.plugins);
    d.lightPlugins  = list(info_.light_plugins);
    d.mediumPlugins = list(info_.medium_plugins);

    const int w = info_.screenshot_width, h = info_.screenshot_height;
    if (w > 0 && h > 0) {
      const auto pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
      const bool rgba   = info_.screenshot.size() == pixels * 4;
      if (rgba || info_.screenshot.size() == pixels * 3) {
        d.screenshot = QImage(info_.screenshot.data(), w, h, w * (rgba ? 4 : 3),
                              rgba ? QImage::Format_RGBA8888 : QImage::Format_RGB888)
                           .copy();
      }
    }
    return d;
  }

private:
  ::gmm::gamebryo::SaveInfo info_;
};

class GameFallout4 : public IPluginGame,
                     public gmm::IGameBuilds,
                     public gmm::IGameLayout,
                     public gmm::ISaveReader {
  Q_OBJECT
  Q_PLUGIN_METADATA(IID "org.gamemodmanager.Fallout4")
  Q_INTERFACES(MOBase::IPlugin MOBase::IPluginGame MOBase::gmm::IGameBuilds
                   MOBase::gmm::IGameLayout MOBase::gmm::ISaveReader)

public:
  // -- IPlugin
  bool init(IOrganizer *) override { return true; }
  QString name() const override { return "Fallout 4"; }
  QString author() const override { return "GameModManager Team"; }
  QString description() const override {
    return "Fallout 4 game support (plugins.txt load order, Data/ layout, "
           "BA2 archives, Fallout4.ccc Creation Club)";
  }
  VersionInfo version() const override { return VersionInfo(3, 0, 0); }
  QList<PluginSetting> settings() const override { return {}; }

  // -- IPluginGame: identity
  QString gameName() const override { return "Fallout 4"; }
  QString gameShortName() const override { return kFolder; }
  QString gameNexusName() const override { return "fallout4"; }
  QString steamAPPId() const override { return "377160"; }
  int nexusGameID() const override { return 1151; }
  QStringList validShortNames() const override { return {}; }
  QString lootGameName() const override { return "fallout4"; }
  QStringList primarySources() const override { return {"Nexus Mods"}; }
  QIcon gameIcon() const override { return {}; }

  // -- files and folders
  QString binaryName() const override { return "Fallout4.exe"; }
  QString getLauncherName() const override { return "Fallout4Launcher.exe"; }
  QList<ExecutableInfo> executables() const override {
    QList<ExecutableInfo> list;
    for (const char *exe : {"Fallout4.exe", "Fallout4Launcher.exe", "f4se_loader.exe"})
      list << ExecutableInfo(QString(exe).section('.', 0, 0),
                             QFileInfo(gameDirectory().filePath(exe)));
    return list;
  }
  QList<ExecutableForcedLoadSetting> executableForcedLoads() const override {
    return {};
  }
  void detectGame() override {}
  bool isInstalled() const override { return looksValid(gameDirectory()); }
  bool looksValid(const QDir &dir) const override {
    return !dir.path().isEmpty() && dir.exists(binaryName());
  }
  void setGamePath(const QString &path) override { path_ = path; }
  QDir gameDirectory() const override { return QDir(path_); }
  QDir dataDirectory() const override { return gameDirectory().filePath("Data"); }
  QDir documentsDirectory() const override {
    return getKnownFolder(FOLDERID_Documents).filePath("My Games/" + kFolder);
  }
  QDir savesDirectory() const override {
    return documentsDirectory().filePath("Saves");
  }
  QString gameVersion() const override {
    return getFileVersion(gameDirectory().filePath(binaryName()));
  }
  void setGameVariant(const QString &) override {}

  void initializeProfile(const QDir &directory,
                         ProfileSettings settings) const override {
    if (!settings.testFlag(CONFIGURATION))
      return;
    for (const auto &ini : iniFiles()) {
      const QString target = directory.filePath(ini);
      if (!QFile::exists(target))
        QFile::copy(documentsDirectory().filePath(ini), target);
    }
  }
  QStringList iniFiles() const override {
    return {"Fallout4.ini", "Fallout4Prefs.ini", "Fallout4Custom.ini"};
  }

  // -- load order
  QStringList primaryPlugins() const override {
    return {"Fallout4.esm",        "DLCRobot.esm",        "DLCworkshop01.esm",
            "DLCCoast.esm",        "DLCworkshop02.esm",   "DLCworkshop03.esm",
            "DLCNukaWorld.esm",    "DLCUltraHighResolution.esm"};
  }
  QStringList DLCPlugins() const override { return primaryPlugins().mid(1); }
  QStringList CCPlugins() const override {
    QStringList plugins;
    QFile ccc(gameDirectory().filePath("Fallout4.ccc"));
    if (!path_.isEmpty() && ccc.open(QIODevice::ReadOnly)) {
      QTextStream in(&ccc);
      for (QString line; in.readLineInto(&line);)
        if (!line.trimmed().isEmpty())
          plugins << line.trimmed();
    }
    return plugins;
  }
  LoadOrderMechanism loadOrderMechanism() const override {
    return LoadOrderMechanism::PluginsTxt;
  }
  SortMechanism sortMechanism() const override { return SortMechanism::LOOT; }

  // -- saves
  std::vector<std::shared_ptr<const ISaveGame>>
  listSaves(QDir folder) const override {
    std::vector<std::shared_ptr<const ISaveGame>> saves;
    for (const auto &file : folder.entryInfoList({"*.fos"}, QDir::Files))
      if (auto save = readSave(file.filePath()))
        saves.push_back(std::move(save));
    return saves;
  }
  std::shared_ptr<const ISaveGame> readSave(const QString &path) const override {
    ::gmm::gamebryo::Fallout4SaveGame parser(path.toStdString(), "Fallout4");
    auto info = parser.parse();
    if (info.pc_name.empty())  // not a readable save
      return nullptr;
    return std::make_shared<Fallout4Save>(std::move(info));
  }

  // -- GMM: the builds supported (Windows; on Linux that means Proton)
  QList<gmm::GameBuild> gameBuilds() const override {
    return {{gmm::Platform::Windows, {}, {}, {}}};
  }

  // -- GMM: main window layout and facts MO2 has no method for
  QList<gmm::GameTab> gameTabs() const override {
    return {
        {"plugins", "Plugins", "Data/",
         "ESP/ESM/ESL plugin load order via plugins.txt", "", "", "archives", ""},
        {"archives", "Archives", "Data/", "BA2 archive files loaded by the game engine",
         "", "", "downloads", ""},
        {"saves", "Saves", "Documents/My Games/Fallout4/Saves/",
         "Save game files (.fos, .f4se)", "", "", "downloads", "data"},
        {"downloads", "Downloads", "downloads/", "Download mods from Nexus Mods", "nxm",
         "nexusmods.com", "", ""},
        {"data", "Data", "", "Virtual file system view of the game's Data folder", "",
         "", "downloads", "archives"}};
  }
  QMap<QString, QString> gameKnowledge() const override {
    return {
        {"mod_counter_label", "Plugins"},
        {"mod_valid_dirs",
         "interface,meshes,music,scripts,sound,strings,textures,trees,video,"
         "materials,f4se,distantlod,asi,Tools,MCM,distantland,mits,dllplugins,"
         "CalienteTools,shadersfx,aaf"},
        {"mod_valid_exts", "esp,esm,esl,ba2,modgroups,ini,csg,cdx"},
        {"case_sensitive", "false"},
        {"localappdata_folder", kFolder},
        {"mygames_folder", kFolder},
        {"game_icon_url",
         "https://cdn.cloudflare.steamstatic.com/steamcommunity/public/images/apps/"
         "377160/4779b4257a79b821717aaec10e6ddd5074bb5680.ico"},
        {"creation_club_file", "Fallout4.ccc"},
        {"save_extensions", "fos"},
        {"loot_masterlist_repo", "fallout4"}};
  }

private:
  QString path_;
};

}  // namespace

#include "Fallout4.moc"
