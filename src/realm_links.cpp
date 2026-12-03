#include "realm_links.hpp"
#include <fstream>
#include <sstream>

namespace darkcraft {
std::vector<PortalLink> loadLinks(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::vector<PortalLink> links;
    std::string line;
    while(std::getline(in,line)) {
        if(line.find_first_not_of(" \t\r")==std::string::npos) continue;
        PortalLink entry;
        std::istringstream row(line);
        if(!(row>>entry.overworld.base.x>>entry.overworld.base.y>>entry.overworld.base.z>>entry.overworld.alongX
               >>entry.sorrow.base.x>>entry.sorrow.base.y>>entry.sorrow.base.z>>entry.sorrow.alongX))
            throw std::runtime_error("Invalid Sorrow portal registry.");
        if((row>>std::ws).peek()!=EOF) {
            if(!(row>>entry.overworld.width>>entry.overworld.height>>entry.sorrow.width>>entry.sorrow.height))
                throw std::runtime_error("Invalid Sorrow portal dimensions.");
            if((row>>std::ws).peek()!=EOF &&
               (!(row>>entry.overworld.flat>>entry.sorrow.flat) || (row>>std::ws).peek()!=EOF))
                throw std::runtime_error("Invalid Sorrow portal plane.");
        }
        const auto valid=[](Portal p) {
            return std::abs(double(p.base.x))<Overworld::horizontalLimit-8 &&
                   std::abs(double(p.base.z))<Overworld::horizontalLimit-8 &&
                   p.width>=4 && p.height>=4 && std::max(p.width,p.height)>=5 &&
                   double(p.base.x)+(p.alongX || p.flat ? p.width : 0)<=Overworld::horizontalLimit &&
                   double(p.base.z)+(p.flat ? p.height : !p.alongX ? p.width : 0)<=Overworld::horizontalLimit &&
                   p.base.y>=minY && p.base.y+double(p.flat?1:p.height)<=maxY;
        };
        if(!valid(entry.overworld) || !valid(entry.sorrow) || links.size()>=16384)
            throw std::runtime_error("Invalid Sorrow portal registry.");
        links.push_back(entry);
    }

    return links;
}
void saveLinks(const std::filesystem::path& path,const std::vector<PortalLink>& links) {
    auto temp=path;temp+=".tmp";
    std::ofstream out(temp);
    const auto write=[&](Portal p){out<<p.base.x<<' '<<p.base.y<<' '<<p.base.z<<' '<<p.alongX<<' ';};
    for(const auto& entry:links) {write(entry.overworld);write(entry.sorrow);out<<entry.overworld.width<<' '<<entry.overworld.height<<' '<<entry.sorrow.width<<' '<<entry.sorrow.height<<' '<<entry.overworld.flat<<' '<<entry.sorrow.flat<<'\n';}
    out.close();
    if(!out) throw std::runtime_error("Could not save Sorrow portal links.");
    std::filesystem::rename(temp,path);
}
std::filesystem::path realmRoot(const std::filesystem::path& root,Dimension dimension) {
    return dimension==Dimension::sorrow?root/"sorrow":root;
}
Vec3 portalExit(Portal p) {
    const auto e=p.flat?p.cell(1,0,1):p.cell(1,1,1);
    return {e.x+.5,double(e.y),e.z+.5};
}
}
