#ifndef __REMOTE_SPRITE_H__
#define __REMOTE_SPRITE_H__

#include "network/Downloader.h"
#include "axmol.h"

namespace opendw
{

/*
 * Sprite that is downloaded from a (remote) URL.
 */
class RemoteSprite : public ax::Sprite
{
public:
    virtual ~RemoteSprite() override;

    static RemoteSprite* createWithURL(std::string_view url);

    bool initWithURL(std::string_view url);

    void onDataTaskSuccess(std::vector<unsigned char>& data);

private:
    ax::network::Downloader* _downloader;
};

}  // namespace opendw

#endif  // __REMOTE_SPRITE_H__
