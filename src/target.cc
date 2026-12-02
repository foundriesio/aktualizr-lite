#include "target.h"

#include <cctype>

#include <boost/algorithm/string/join.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>

#include "logging/logging.h"

const std::string Target::InitialTarget{"Initial Target"};

std::string Target::validateApp(const std::string& name, const std::string& uri) {
  // App names and URIs come from (signed) Target metadata but are passed to
  // composectl through a shell and used to build filesystem paths. Reject
  // anything that could be shell syntax (the allow list), a composectl option
  // (leading '-') or path traversal ('.'/'..'); requiring an alphanumeric first
  // character covers the latter two, and '/' is not allowed in a name. Returns
  // an error message, or "" when the values are safe.
  static const std::string kNameChars{"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-"};
  static const std::string kUriChars{kNameChars + ":/@+"};
  const auto check = [](const std::string& what, const std::string& value, const std::string& allowed) -> std::string {
    if (value.empty()) {
      return what + " is empty";
    }
    if (std::isalnum(static_cast<unsigned char>(value[0])) == 0) {
      return what + " does not start with an alphanumeric character: " + value;
    }
    if (value.find_first_not_of(allowed) != std::string::npos) {
      return "invalid characters in " + what + ": " + value;
    }
    return "";
  };
  const auto name_err{check("App name", name, kNameChars)};
  if (!name_err.empty()) {
    return name_err;
  }
  return check("App URI", uri, kUriChars);
}

bool Target::hasTag(const Uptane::Target& target, const std::vector<std::string>& tags) {
  if (tags.empty()) {
    return true;
  }

  const auto target_tags = target.custom_data()[TagField];
  for (Json::ValueConstIterator ii = target_tags.begin(); ii != target_tags.end(); ++ii) {
    auto target_tag = (*ii).asString();
    if (std::find(tags.begin(), tags.end(), target_tag) != tags.end()) {
      return true;
    }
  }
  return false;
}

void Target::setCorrelationID(Uptane::Target& target) {
  std::string id = target.custom_version();
  if (id.empty()) {
    id = target.filename();
  }
  boost::uuids::uuid tmp = boost::uuids::random_generator()();
  target.setCorrelationId(id + "-" + boost::uuids::to_string(tmp));
}

std::string Target::ostreeURI(const Uptane::Target& target) {
  std::string uri;
  auto uri_json = target.custom_data().get("compose-apps-uri", Json::Value(Json::nullValue));
  if (!uri_json.empty()) {
    uri = uri_json.asString();
  }
  return uri;
}

Json::Value Target::appsJson(const Uptane::Target& target) {
  return target.custom_data().get(Target::ComposeAppField, Json::Value(Json::nullValue));
}

std::string Target::appsStr(const Uptane::Target& target,
                            const boost::optional<std::vector<std::string>>& app_shortlist) {
  std::vector<std::string> apps;
  for (const auto& app : Target::Apps(target)) {
    if (!app_shortlist ||
        (*app_shortlist).end() != std::find((*app_shortlist).begin(), (*app_shortlist).end(), app.name)) {
      apps.push_back(app.name);
    }
  }
  return boost::algorithm::join(apps, ",");
}

void Target::log(const std::string& prefix, const Uptane::Target& target,
                 boost::optional<std::vector<std::string>> app_shortlist) {
  auto name = target.filename();
  if (target.custom_version().length() > 0) {
    name = target.custom_version();
  }
  LOG_INFO << prefix + name << "\tsha256:" << target.sha256Hash();

  bool print_title{true};
  for (const auto& app : Target::Apps(target)) {
    if (print_title) {
      LOG_INFO << "\tDocker Compose Apps:";
      print_title = false;
    }
    std::string app_status =
        (!app_shortlist || std::find(app_shortlist->begin(), app_shortlist->end(), app.name) != app_shortlist->end())
            ? "on "
            : "off";
    LOG_INFO << "\t" << app_status << ": " << app.name << " -> " << app.uri;
  }
}

Uptane::Target Target::fromTufTarget(const TufTarget& target) {
  Json::Value target_json;
  target_json["hashes"]["sha256"] = target.Sha256Hash();
  target_json["length"] = 0;
  target_json["custom"] = target.Custom();
  return Uptane::Target{target.Name(), target_json};
}

TufTarget Target::toTufTarget(const Uptane::Target& target) {
  int ver = -1;
  try {
    if (!isInitial(target)) {
      ver = std::stoi(target.custom_version(), nullptr, 0);
    }
  } catch (const std::invalid_argument& exc) {
    LOG_ERROR << "Invalid version number format: " << exc.what();
  }

  return TufTarget{target.filename(), target.sha256Hash(), ver, target.custom_data()};
}

Uptane::Target Target::updateCustom(const Uptane::Target& target, const Json::Value& custom) {
  // Uptane::Target::updateCustom() method not only update custom,
  // but also adds hw-ids and ECUs even if the one already present in the source Target.
  // This method updates Target custom without changing any other field.
  Json::Value target_json;
  target_json["hashes"]["sha256"] = target.sha256Hash();
  target_json["length"] = target.length();
  target_json["custom"] = custom;
  return Uptane::Target{target.filename(), target_json};
}

bool Target::isUnknown(const Uptane::Target& target) {
  // "unknown" - a valid target that refers to an ostree hash that a device was or is successfully booted on.
  // It's "unknown" because there is no corresponding TUF Target in the DB/TUF Targets metadata.
  // See OstreeManager::getCurrent() for more details
  return target.IsValid() && target.filename() == "unknown";
}

Uptane::Target Target::toInitial(const Uptane::Target& target, const std::string& hw_id) {
  Json::Value target_json;
  Json::Value custom;

  custom["targetFormat"] = target.type();
  custom["hardwareIds"][0] = hw_id;
  target_json["hashes"]["sha256"] = target.sha256Hash();
  target_json["length"] = 0;
  target_json["custom"] = custom;
  return {InitialTarget, target_json};
}
