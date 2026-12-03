#pragma once

#include "portals.hpp"

namespace darkcraft {
struct PortalLink { Portal overworld,sorrow; };
std::vector<PortalLink> loadLinks(const std::filesystem::path& path);
void saveLinks(const std::filesystem::path& path,const std::vector<PortalLink>& links);
std::filesystem::path realmRoot(const std::filesystem::path& root,Dimension dimension);
Vec3 portalExit(Portal portal);
}
