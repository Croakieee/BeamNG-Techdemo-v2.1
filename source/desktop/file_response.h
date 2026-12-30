#pragma once

#include "include/cef_resource_handler.h"

#include <optional>
#include <string>

namespace beamng {

class FileResponse final : public CefResourceHandler {
public:
    FileResponse(std::optional<std::string> content, std::string type);

    bool Open(CefRefPtr<CefRequest> request, bool& handled, CefRefPtr<CefCallback> callback) override;
    void GetResponseHeaders(CefRefPtr<CefResponse> response, int64_t& length, CefString& redirect) override;
    bool Skip(int64_t count, int64_t& skipped, CefRefPtr<CefResourceSkipCallback> callback) override;
    bool Read(void* output, int size, int& count, CefRefPtr<CefResourceReadCallback> callback) override;
    void Cancel() override {}

private:
    std::string content_;
    std::string type_;
    std::size_t begin_ = 0;
    std::size_t end_ = 0;
    std::size_t position_ = 0;
    bool found_ = false;
    bool partial_ = false;

    IMPLEMENT_REFCOUNTING(FileResponse);
};

}
