#include "desktop/file_response.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace beamng {

FileResponse::FileResponse(std::optional<std::string> content, std::string type) : type_(std::move(type)), found_(content.has_value())
{
    content_ = std::move(content).value_or("");
    end_ = content_.size();
}

bool FileResponse::Open(CefRefPtr<CefRequest> request, bool& handled, CefRefPtr<CefCallback>)
{
    handled = true;
    const std::string range = request->GetHeaderByName("Range");
    unsigned long long first = 0;
    unsigned long long last = 0;
    const int numbers = std::sscanf(range.c_str(), "bytes=%llu-%llu", &first, &last);
    if (numbers >= 1 && first < content_.size()) {
        partial_ = true;
        begin_ = static_cast<std::size_t>(first);
        if (numbers == 2 && last >= first)
            end_ = std::min(static_cast<std::size_t>(last) + 1, content_.size());
    }
    position_ = begin_;
    return true;
}

void FileResponse::GetResponseHeaders(CefRefPtr<CefResponse> response, int64_t& length, CefString&)
{
    response->SetStatus(!found_ ? 404 : partial_ ? 206 : 200);
    response->SetStatusText(!found_ ? "Not Found" : partial_ ? "Partial Content" : "OK");
    response->SetMimeType(type_);
    response->SetHeaderByName("Cache-Control", "no-cache", true);
    response->SetHeaderByName("Accept-Ranges", "bytes", true);
    if (partial_)
        response->SetHeaderByName("Content-Range", "bytes " + std::to_string(begin_) + "-" + std::to_string(end_ - 1) + "/" + std::to_string(content_.size()), true);
    length = static_cast<int64_t>(end_ - begin_);
}

bool FileResponse::Skip(int64_t count, int64_t& skipped, CefRefPtr<CefResourceSkipCallback>)
{
    skipped = std::min(count, static_cast<int64_t>(end_ - position_));
    position_ += static_cast<std::size_t>(skipped);
    return skipped > 0;
}

bool FileResponse::Read(void* output, int size, int& count, CefRefPtr<CefResourceReadCallback>)
{
    count = static_cast<int>(std::min(static_cast<std::size_t>(size), end_ - position_));
    std::memcpy(output, content_.data() + position_, static_cast<std::size_t>(count));
    position_ += static_cast<std::size_t>(count);
    return count > 0;
}

}
