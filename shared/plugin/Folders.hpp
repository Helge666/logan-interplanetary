// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ostrich != Emu (shared/plugin; Ostrich 32, 55 and 220) -- where an instrument looks for
// the user's ROM images, where it copies the ones picked in the panel, and the Windows
// standalone's settings.  Every path here is a promise to the users of a released plugin:
// never change one (AGENTS.md); add new ones after the old.
//
// On Windows ProgramData comes first: a tool inside an MSIX package sees a virtualised
// %LOCALAPPDATA%, the DAW does not (as Ostrich 220 learnt).

#ifndef OSTRICH_FOLDERS_HPP
#define OSTRICH_FOLDERS_HPP

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace ostrich {

/// A path as UTF-8 in a std::string (C++20's u8string() is a different type).
inline std::string pstr(const std::filesystem::path &p)
{
	const auto u = p.u8string();
	return std::string(u.begin(), u.end());
}

/// A UTF-8 string as a path.
inline std::filesystem::path upath(const std::string &s)
{
	return std::filesystem::path(reinterpret_cast<const char8_t *>(s.c_str()));
}

namespace detail {
inline void addEnvDir(std::vector<std::filesystem::path> &dirs, const char *name, const std::string &tail)
{
	if (const char *v = std::getenv(name))
		if (*v) dirs.push_back((upath(v) / upath(tail)).make_preferred());
}
} // namespace detail

/// Where the user puts the images, most specific first: the folder in the environment
/// variable `env` (for tests), then "<name>/roms" in the user's and the system's data
/// folders, for each of `names` in turn (an instrument's old names after its own).
inline std::vector<std::filesystem::path> romDirs(const char *env, std::initializer_list<const char *> names)
{
	std::vector<std::filesystem::path> dirs;
	detail::addEnvDir(dirs, env, "");
	for (const char *name : names)
	{
		const std::string roms = std::string(name) + "/roms";
#ifdef _WIN32
		detail::addEnvDir(dirs, "PROGRAMDATA", roms);
		detail::addEnvDir(dirs, "LOCALAPPDATA", roms);
		detail::addEnvDir(dirs, "USERPROFILE", "Documents/" + roms);
#else
		detail::addEnvDir(dirs, "XDG_DATA_HOME", roms);
		detail::addEnvDir(dirs, "HOME", ".local/share/" + roms);
		dirs.push_back("/usr/share/" + roms);
#endif
	}
	return dirs;
}

/// Where images the user picks in the panel are copied to: the first of these that takes
/// them.  romDirs() searches them all.
inline std::vector<std::filesystem::path> installDirs(const char *name)
{
	std::vector<std::filesystem::path> dirs;
	const std::string roms = std::string(name) + "/roms";
#ifdef _WIN32
	detail::addEnvDir(dirs, "PROGRAMDATA", roms);
	detail::addEnvDir(dirs, "LOCALAPPDATA", roms);
	detail::addEnvDir(dirs, "USERPROFILE", "Documents/" + roms);
#else
	detail::addEnvDir(dirs, "XDG_DATA_HOME", roms);
	detail::addEnvDir(dirs, "HOME", ".local/share/" + roms);
#endif
	return dirs;
}

/// A setting of the Windows standalone, per user: %LOCALAPPDATA%\<name>\<file>.  Empty
/// elsewhere: the plugins have their host's session, and on Linux JACK keeps the rest.
inline std::filesystem::path standaloneSettingFile(const char *name, const char *file)
{
#ifdef _WIN32
	if (const wchar_t *v = _wgetenv(L"LOCALAPPDATA"))
		if (*v)
			return std::filesystem::path(v) / upath(name) / upath(file);
#else
	(void)name;
	(void)file;
#endif
	return std::filesystem::path();
}

/// The user's settings folder of an instrument, for every instance and the next session:
/// %APPDATA%\<name> on Windows, $XDG_CONFIG_HOME/<name> or ~/.config/<name> elsewhere.
/// Empty when none can be found.  (From Ostrich 220's panel, where it keeps folders.txt.)
inline std::filesystem::path configDir(const char *name)
{
#ifdef _WIN32
	if (const wchar_t *v = _wgetenv(L"APPDATA"))
		if (*v)
			return (std::filesystem::path(v) / upath(name)).make_preferred();
#else
	if (const char *x = std::getenv("XDG_CONFIG_HOME"))
		if (*x)
			return upath(x) / upath(name);
	if (const char *home = std::getenv("HOME"))
		if (*home)
			return upath(home) / ".config" / upath(name);
#endif
	return std::filesystem::path();
}

namespace detail {
inline std::vector<std::string> readLines(const std::filesystem::path &p)
{
	std::vector<std::string> lines;
	if (p.empty())
		return lines;
#ifdef _WIN32
	FILE *f = _wfopen(p.c_str(), L"rb");
#else
	FILE *f = std::fopen(p.c_str(), "rb");
#endif
	if (f == nullptr)
		return lines;
	std::string line;
	for (int c; (c = std::fgetc(f)) != EOF; )
		if (c == '\n')
		{
			lines.push_back(line);
			line.clear();
		}
		else if (c != '\r')
			line += char(c);
	if (!line.empty())
		lines.push_back(line);
	std::fclose(f);
	return lines;
}

inline std::filesystem::path foldersFile(const char *name)
{
	const std::filesystem::path d = configDir(name);
	return d.empty() ? d : d / "folders.txt";
}
} // namespace detail

/// The folder a file of `kind` was last picked from (lines "<kind> <folder>" in the
/// settings folder's folders.txt), or "".
inline std::string lastFolder(const char *name, const std::string &kind)
{
	for (const std::string &l : detail::readLines(detail::foldersFile(name)))
		if (l.compare(0, kind.size() + 1, kind + " ") == 0)
			return l.substr(kind.size() + 1);
	return std::string();
}

inline void rememberFolder(const char *name, const std::string &kind, const std::string &dir)
{
	const std::filesystem::path p = detail::foldersFile(name);
	if (p.empty() || dir.empty() || dir.find('\n') != std::string::npos)
		return;
	std::vector<std::string> lines;
	for (const std::string &l : detail::readLines(p))
		if (l.compare(0, kind.size() + 1, kind + " ") != 0)
			lines.push_back(l);
	lines.push_back(kind + " " + dir);
	std::error_code ec;
	std::filesystem::create_directories(p.parent_path(), ec);
#ifdef _WIN32
	FILE *f = _wfopen(p.c_str(), L"wb");
#else
	FILE *f = std::fopen(p.c_str(), "wb");
#endif
	if (f == nullptr)
		return;
	for (const std::string &l : lines)
		std::fprintf(f, "%s\n", l.c_str());
	std::fclose(f);
}

} // namespace ostrich

#endif // OSTRICH_FOLDERS_HPP
