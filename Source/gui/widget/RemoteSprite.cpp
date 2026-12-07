#include "RemoteSprite.h"

#include "util/MathUtil.h"
#include "CommonDefs.h"

USING_NS_AX;

namespace opendw
{

RemoteSprite::~RemoteSprite()
{
    AX_SAFE_DELETE(_downloader);
}

RemoteSprite* RemoteSprite::createWithURL(std::string_view url)
{
    CREATE_INIT(RemoteSprite, initWithURL, url);
}

bool RemoteSprite::initWithURL(std::string_view url)
{
    if (!initWithTexture(_director->getTextureCache()->getWhiteTexture(), Rect::ZERO))
    {
        return false;
    }

    _downloader = new network::Downloader();
    _downloader->createDownloadDataTask(url);
    _downloader->onDataTaskSuccess = [this](const network::DownloadTask& task, std::vector<unsigned char>& data) {
        onDataTaskSuccess(data);
    };
    return true;
}

void RemoteSprite::onDataTaskSuccess(std::vector<unsigned char>& data)
{
    if (Image image; image.initWithImageData(data.data(), data.size(), false))
    {
        auto* texture = new Texture2D();
        texture->autorelease();
        texture->initWithImage(&image);
        setTexture(texture);  // Sprite will take ownership of the texture
        Rect rect;
        rect.size = texture->getContentSize();
        Size currentSize = _contentSize;
        setTextureRect(rect);
        math_util::scaleToSize(this, currentSize);  // Keep original absolute size
    }
}

}  // namespace opendw
