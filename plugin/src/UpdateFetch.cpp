#include "UpdateFetch.h"

#include <windows.h>

#include <winhttp.h>

#include "UpdateNoticeLogic.h"

namespace obng::plugin {

namespace {

// Loaded when asked for, so that a start with the check off never touches it.
struct WinHttp {
	decltype(&WinHttpOpen) open = nullptr;
	decltype(&WinHttpSetTimeouts) setTimeouts = nullptr;
	decltype(&WinHttpConnect) connect = nullptr;
	decltype(&WinHttpOpenRequest) openRequest = nullptr;
	decltype(&WinHttpSendRequest) send = nullptr;
	decltype(&WinHttpReceiveResponse) receive = nullptr;
	decltype(&WinHttpQueryHeaders) queryHeaders = nullptr;
	decltype(&WinHttpReadData) read = nullptr;
	decltype(&WinHttpCloseHandle) close = nullptr;

	bool Load() {
		const HMODULE module = LoadLibraryExA("winhttp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		return module != nullptr && Get(module, "WinHttpOpen", open) && Get(module, "WinHttpSetTimeouts", setTimeouts) &&
		       Get(module, "WinHttpConnect", connect) && Get(module, "WinHttpOpenRequest", openRequest) && Get(module, "WinHttpSendRequest", send) &&
		       Get(module, "WinHttpReceiveResponse", receive) && Get(module, "WinHttpQueryHeaders", queryHeaders) &&
		       Get(module, "WinHttpReadData", read) && Get(module, "WinHttpCloseHandle", close);
	}

private:
	template <typename Fn>
	static bool Get(HMODULE module, const char* name, Fn& out) {
		out = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(module, name)));
		return out != nullptr;
	}
};

// A WinHTTP handle that closes itself.
class Handle {
public:
	Handle(const WinHttp& api, HINTERNET handle) : api_(api), handle_(handle) {}
	~Handle() {
		if (handle_ != nullptr) {
			api_.close(handle_);
		}
	}
	Handle(const Handle&) = delete;
	Handle& operator=(const Handle&) = delete;
	operator HINTERNET() const { return handle_; }

private:
	const WinHttp& api_;
	HINTERNET handle_;
};

constexpr int kTimeoutMs = 5000;
constexpr std::size_t kMostBytes = 32768;  // the tag stands near the top, before the release text

LatestRelease Failed(const char* step) {
	return {{}, std::string(step) + " failed (" + std::to_string(GetLastError()) + ")"};
}

}  // namespace

LatestRelease FetchLatestRelease() {
	WinHttp api;
	if (!api.Load()) {
		return Failed("loading winhttp.dll");
	}
	const wchar_t* const agent = L"OBNG-update-check";  // GitHub refuses a request without one
	HINTERNET opened = api.open(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
	if (opened == nullptr) {  // before Windows 8.1
		opened = api.open(agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
	}
	const Handle session(api, opened);
	if (session == nullptr) {
		return Failed("WinHttpOpen");
	}
	api.setTimeouts(session, kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
	const Handle connection(api, api.connect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
	if (connection == nullptr) {
		return Failed("the connection");
	}
	const Handle request(api, api.openRequest(connection, L"GET", L"/repos/Naragorn/OBNG/releases/latest", nullptr, nullptr, nullptr,
	                                          WINHTTP_FLAG_SECURE));
	if (request == nullptr || !api.send(request, L"Accept: application/vnd.github+json\r\n", static_cast<DWORD>(-1), nullptr, 0, 0, 0) ||
	    !api.receive(request, nullptr)) {
		return Failed("the request");
	}
	DWORD status = 0;
	DWORD size = sizeof(status);
	if (!api.queryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr)) {
		return Failed("reading the status");
	}
	if (status != 200) {
		return {{}, "GitHub answered with status " + std::to_string(status)};
	}
	std::string body(kMostBytes, '\0');
	std::size_t length = 0;
	DWORD got = 0;
	while (length < body.size() && api.read(request, body.data() + length, static_cast<DWORD>(body.size() - length), &got) && got != 0) {
		length += got;
	}
	const std::string_view tag = update_notice::TagName(std::string_view(body).substr(0, length));
	if (tag.empty()) {
		return {{}, "no tag_name in the answer of " + std::to_string(length) + " bytes"};
	}
	return {std::string(tag), {}};
}

}  // namespace obng::plugin
