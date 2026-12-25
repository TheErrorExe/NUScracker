/*
 * NUScracker - A homebrew app for downloading content from NUS
 * Copyright (C) 2026  TheErrorExe
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <curl/curl.h>
#include <wiisocket.h>
#include "net.h"
#include "log.h"

static bool g_net_ok = false;
static net_retry_fn g_retry_notify = NULL;

void net_set_retry_notify(net_retry_fn fn)
{
	g_retry_notify = fn;
}
static char g_err[160] = "";

const char *net_error(void)
{
	return g_err;
}

static void seterr(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_err, sizeof(g_err), fmt, ap);
	va_end(ap);
	LOG("net: %s", g_err);
}

bool net_ensure(void)
{
	if (g_net_ok) return true;

	LOG("initializing network via wiisocket...");
	for (int attempt = 0; attempt < 10; attempt++) {
		int res = wiisocket_init();
		if (res >= 0) { // 0 = success, 1 = already loaded
			curl_global_init(CURL_GLOBAL_ALL);
			LOG("network up via wiisocket (attempt %d)", attempt + 1);
			g_net_ok = true;
			return true;
		}
		LOG("wiisocket_init attempt %d returned %d, retrying...", attempt + 1, res);
		usleep(500000);
	}

	seterr("network init failed (wiisocket). Check your connection settings.");
	return false;
}

struct CurlProgressHelper {
	net_progress_fn cb;
	void *ctx;
};

static int curl_xfer_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow)
{
	(void)ultotal;
	(void)ulnow;
	struct CurlProgressHelper *helper = (struct CurlProgressHelper *)clientp;
	if (helper && helper->cb) {
		if (!helper->cb((u64)dlnow, (u64)dltotal, helper->ctx)) {
			return 1;
		}
	}
	return 0;
}

static CURL *setup_curl(const char *url, struct CurlProgressHelper *helper)
{
	if (!net_ensure()) return NULL;

	CURL *curl = curl_easy_init();
	if (!curl) {
		seterr("curl_easy_init failed (out of memory)");
		return NULL;
	}

	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);

	const char *ua = strstr(url, "wii.com") ? "wii libnup/1.0" :
	"NUScracker-Wii/1.0 (github.com/TheErrorExe/NUScracker)";
	curl_easy_setopt(curl, CURLOPT_USERAGENT, ua);

	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "HTTP,HTTPS");

	if (helper && helper->cb) {
		curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_xfer_cb);
		curl_easy_setopt(curl, CURLOPT_XFERINFODATA, helper);
		curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	} else {
		curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);
	}

	return curl;
}

static int handle_curl_result(CURL *curl, CURLcode res, const char *url)
{
	if (res == CURLE_ABORTED_BY_CALLBACK) {
		seterr("cancelled");
		return -9;
	}
	if (res == CURLE_WRITE_ERROR) {
		seterr("write error (disk full or out of memory)");
		return -8;
	}
	if (res == CURLE_OPERATION_TIMEDOUT) {
		seterr("download stalled/timeout (maybe try again)");
		return -6;
	}
	if (res == CURLE_COULDNT_RESOLVE_HOST) {
		seterr("DNS lookup failed: %s", curl_easy_strerror(res));
		return -3;
	}
	if (res != CURLE_OK) {
		seterr("download failed: %s", curl_easy_strerror(res));
		return -6;
	}

	long http_code = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
	if (http_code != 200 && http_code != 206) {
		seterr("HTTP %ld for %s", http_code, url);
		return http_code ? (int)-http_code : -7;
	}

	return 0;
}

typedef struct {
	u8 *buf;
	u32 len;
	u32 cap;
} MemSink;

static size_t mem_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	size_t bytes = size * nmemb;
	MemSink *sink = (MemSink *)userdata;
	if (sink->len + bytes + 1 > sink->cap) {
		u32 new_cap = sink->cap ? sink->cap * 2 : 16384;
		while (new_cap < sink->len + bytes + 1) new_cap *= 2;
		u8 *tmp = realloc(sink->buf, new_cap);
		if (!tmp) return 0;
		sink->buf = tmp;
		sink->cap = new_cap;
	}
	memcpy(sink->buf + sink->len, ptr, bytes);
	sink->len += bytes;
	sink->buf[sink->len] = 0;
	return bytes;
}

static int http_get_mem_once(const char *url, u8 **out, u32 *len, net_progress_fn cb, void *ctx)
{
	*out = NULL;
	*len = 0;

	struct CurlProgressHelper helper = { cb, ctx };
	CURL *curl = setup_curl(url, &helper);
	if (!curl) return -1;

	LOG("GET (mem) %s", url);
	MemSink sink = { 0 };
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, mem_write_cb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);

	CURLcode res = curl_easy_perform(curl);
	int rc = handle_curl_result(curl, res, url);
	curl_easy_cleanup(curl);

	if (rc < 0) {
		free(sink.buf);
		return rc;
	}

	*out = sink.buf;
	*len = sink.len;
	if (!*out) {
		*out = malloc(1);
		if (*out) (*out)[0] = 0;
		*len = 0;
	}

	if (cb) cb(*len, *len, ctx);
	return 0;
}


static bool should_retry(int rc)
{
	return rc == -6;
}

static void retry_wait(int attempt)
{
	LOG("net: retry %d/%d after: %s", attempt, NET_MAX_RETRIES, g_err);
	if (g_retry_notify) g_retry_notify(attempt, NET_MAX_RETRIES, g_err);
	usleep(1000000);
}

int http_get_mem(const char *url, u8 **out, u32 *len, net_progress_fn cb, void *ctx)
{
	int rc = http_get_mem_once(url, out, len, cb, ctx);
	for (int attempt = 1; attempt <= NET_MAX_RETRIES && should_retry(rc); attempt++) {
		retry_wait(attempt);
		rc = http_get_mem_once(url, out, len, cb, ctx);
	}
	return rc;
}

static size_t file_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	FILE *f = (FILE *)userdata;
	return fwrite(ptr, size, nmemb, f);
}

static int http_get_file_once(const char *url, const char *path, net_progress_fn cb, void *ctx)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		seterr("cannot create %s", path);
		return -8;
	}

	struct CurlProgressHelper helper = { cb, ctx };
	CURL *curl = setup_curl(url, &helper);
	if (!curl) {
		fclose(f);
		remove(path);
		return -1;
	}

	LOG("GET (file) %s -> %s", url, path);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, file_write_cb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);

	CURLcode res = curl_easy_perform(curl);
	int rc = handle_curl_result(curl, res, url);

	curl_off_t dl_size = 0;
	curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &dl_size);
	curl_easy_cleanup(curl);
	fclose(f);

	if (rc < 0) {
		remove(path);
		return rc;
	}

	if (cb) cb((u64)dl_size, (u64)dl_size, ctx);
	return 0;
}

int http_get_file(const char *url, const char *path, net_progress_fn cb, void *ctx)
{
	int rc = http_get_file_once(url, path, cb, ctx);
	for (int attempt = 1; attempt <= NET_MAX_RETRIES && should_retry(rc); attempt++) {
		retry_wait(attempt);
		rc = http_get_file_once(url, path, cb, ctx);
	}
	return rc;
}
