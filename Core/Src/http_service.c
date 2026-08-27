#include "http_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "http/http_server.h"
#include "http/mime.h"
#include "ota_service.h"
#include "ota_workflow.h"
#include "auth_service.h"
#include "main.h"

#define APP_HTTP_CONNECTIONS 4U
#define UPLOAD_CHUNK_SIZE 256U

static HttpServerContext serverContext;
static HttpConnection connections[APP_HTTP_CONNECTIONS];

static error_t SendJson(HttpConnection *connection, uint_t statusCode,
                        const char *json, size_t length)
{
  error_t error;
  connection->response.version = connection->request.version;
  connection->response.statusCode = statusCode;
  connection->response.keepAlive = FALSE;
  connection->response.noCache = TRUE;
  connection->response.contentType = mimeGetType(".json");
  connection->response.chunkedEncoding = FALSE;
  connection->response.contentLength = length;
  error = httpWriteHeader(connection);
  if(error) return error;
  error = httpWriteStream(connection, json, length);
  if(error) return error;
  return httpCloseStream(connection);
}

static error_t SendMethodNotAllowed(HttpConnection *connection)
{
  static const char body[] = "{\"error\":\"method_not_allowed\"}";
  return SendJson(connection, 405U, body, sizeof(body) - 1U);
}

static error_t SendUnauthorized(HttpConnection *connection)
{
  static const char body[] = "{\"error\":\"unauthorized\"}";
  return SendJson(connection, 401U, body, sizeof(body) - 1U);
}

static error_t SendBadRequest(HttpConnection *connection, const char *detail)
{
  char body[192];
  size_t length = (size_t)snprintf(body, sizeof(body),
    "{\"error\":\"bad_request\",\"detail\":\"%s\"}", detail);
  return SendJson(connection, 400U, body, length);
}

/* Extracts the value of `name` from a raw "a=1&b=2" query string. Returns
   false (leaving out untouched) when the parameter is absent. */
static bool QueryParam(const char *queryString, const char *name, char *out, size_t outSize)
{
  size_t nameLen = strlen(name);
  const char *cursor = queryString;

  if (queryString == NULL) return false;
  while (*cursor != '\0')
  {
    if ((strncmp(cursor, name, nameLen) == 0) && (cursor[nameLen] == '='))
    {
      const char *valueStart = cursor + nameLen + 1U;
      const char *valueEnd = strchr(valueStart, '&');
      size_t valueLen = (valueEnd != NULL) ? (size_t)(valueEnd - valueStart) : strlen(valueStart);
      if (valueLen >= outSize) valueLen = outSize - 1U;
      memcpy(out, valueStart, valueLen);
      out[valueLen] = '\0';
      return true;
    }
    cursor = strchr(cursor, '&');
    if (cursor == NULL) break;
    cursor++;
  }
  return false;
}

/* Accepts exactly "0" or "1" -- any other value (including garbage/out-of-range
   input) is rejected rather than silently defaulting to Slot A. */
static bool ParseSlot(const char *value, OtaSlot *out)
{
  if ((value[0] == '0') && (value[1] == '\0')) { *out = OTA_SLOT_A; return true; }
  if ((value[0] == '1') && (value[1] == '\0')) { *out = OTA_SLOT_B; return true; }
  return false;
}

static bool RequireSession(HttpConnection *connection)
{
  return AuthService_ValidateSession(connection->request.cookie);
}

static bool RequireCsrf(HttpConnection *connection, const char *queryString)
{
  char csrf[AUTH_TOKEN_HEX_LEN + 1U];
  if (!QueryParam(queryString, "csrf", csrf, sizeof(csrf))) return false;
  return AuthService_ValidateStateChanging(connection->request.cookie, csrf);
}

static error_t HandleLogin(HttpConnection *connection)
{
  char password[129];
  size_t received = 0U;
  char sessionHex[AUTH_TOKEN_HEX_LEN + 1U];
  char csrfHex[AUTH_TOKEN_HEX_LEN + 1U];
  char body[160];
  size_t length;
  size_t bodyLength = connection->request.contentLength;

  if (strcasecmp(connection->request.method, "POST")) return SendMethodNotAllowed(connection);
  if ((bodyLength == 0U) || (bodyLength >= sizeof(password)))
  {
    return SendBadRequest(connection, "password_length");
  }
  if (httpReadStream(connection, password, bodyLength, &received, HTTP_FLAG_WAIT_ALL) != NO_ERROR)
  {
    return SendBadRequest(connection, "body_read_failed");
  }
  password[received] = '\0';

  switch (AuthService_Login(password, sessionHex, csrfHex))
  {
    case AUTH_LOGIN_OK:
    {
      char cookie[96];
      (void)snprintf(cookie, sizeof(cookie),
        "session=%s; HttpOnly; SameSite=Strict; Max-Age=3600; Path=/", sessionHex);
      strncpy(connection->response.setCookie, cookie, HTTP_SERVER_COOKIE_MAX_LEN);
      connection->response.setCookie[HTTP_SERVER_COOKIE_MAX_LEN] = '\0';
      length = (size_t)snprintf(body, sizeof(body), "{\"result\":\"ok\",\"csrf\":\"%s\"}", csrfHex);
      return SendJson(connection, 200U, body, length);
    }
    case AUTH_LOGIN_BUSY:
      return SendJson(connection, 409U, "{\"error\":\"session_busy\"}", 24U);
    case AUTH_LOGIN_RATE_LIMITED:
      return SendJson(connection, 429U, "{\"error\":\"rate_limited\"}", 24U);
    case AUTH_LOGIN_RNG_FAILURE:
      return SendJson(connection, 500U, "{\"error\":\"rng_failure\"}", 23U);
    case AUTH_LOGIN_BAD_PASSWORD:
    default:
      return SendUnauthorized(connection);
  }
}

static error_t HandleLogout(HttpConnection *connection)
{
  if (strcasecmp(connection->request.method, "POST")) return SendMethodNotAllowed(connection);
  AuthService_Logout(connection->request.cookie);
  strncpy(connection->response.setCookie, "session=deleted; Max-Age=0; Path=/",
         HTTP_SERVER_COOKIE_MAX_LEN);
  connection->response.setCookie[HTTP_SERVER_COOKIE_MAX_LEN] = '\0';
  return SendJson(connection, 200U, "{\"result\":\"ok\"}", 15U);
}

static error_t HandleAuthStatus(HttpConnection *connection)
{
  char body[96];
  size_t length;
  if (strcasecmp(connection->request.method, "GET")) return SendMethodNotAllowed(connection);
  if (RequireSession(connection))
  {
    char csrfHex[AUTH_TOKEN_HEX_LEN + 1U];
    AuthService_GetCsrfHex(csrfHex);
    length = (size_t)snprintf(body, sizeof(body),
      "{\"authenticated\":true,\"csrf\":\"%s\"}", csrfHex);
  }
  else
  {
    length = (size_t)snprintf(body, sizeof(body), "{\"authenticated\":false}");
  }
  return SendJson(connection, 200U, body, length);
}

static error_t HandleOtaUpload(HttpConnection *connection)
{
  char slotParam[4];
  char sizeParam[16];
  char crcParam[16];
  char majorParam[8];
  char minorParam[8];
  char patchParam[8];
  OtaSlot slot;
  uint32_t imageSize;
  uint32_t expectedCrc;
  uint16_t major = 0U, minor = 0U, patch = 0U;
  uint32_t offset = 0U;
  uint8_t chunk[UPLOAD_CHUNK_SIZE];
  uint8_t buildId[16] = {0};
  OtaWorkflowStatus status;
  char body[192];
  size_t length;
  const char *queryString = connection->request.queryString;

  if (strcasecmp(connection->request.method, "POST")) return SendMethodNotAllowed(connection);
  if (!RequireCsrf(connection, queryString)) return SendUnauthorized(connection);
  if (!QueryParam(queryString, "slot", slotParam, sizeof(slotParam)) ||
      !QueryParam(queryString, "size", sizeParam, sizeof(sizeParam)) ||
      !QueryParam(queryString, "crc", crcParam, sizeof(crcParam)))
  {
    return SendBadRequest(connection, "missing_slot_size_or_crc");
  }
  if (!ParseSlot(slotParam, &slot))
  {
    return SendBadRequest(connection, "invalid_slot");
  }
  imageSize = (uint32_t)strtoul(sizeParam, NULL, 10);
  expectedCrc = (uint32_t)strtoul(crcParam, NULL, 16);
  if (QueryParam(queryString, "major", majorParam, sizeof(majorParam))) major = (uint16_t)atoi(majorParam);
  if (QueryParam(queryString, "minor", minorParam, sizeof(minorParam))) minor = (uint16_t)atoi(minorParam);
  if (QueryParam(queryString, "patch", patchParam, sizeof(patchParam))) patch = (uint16_t)atoi(patchParam);

  if ((imageSize == 0U) || (imageSize > OTA_MASTER_MAX_IMAGE_SIZE) ||
      (imageSize != connection->request.contentLength))
  {
    return SendBadRequest(connection, "size_mismatch");
  }

  OtaService_BeginOperation(slot, "erasing");
  if (OtaWorkflow_BeginUpload(slot, imageSize) != OTA_WORKFLOW_OK)
  {
    OtaService_EndOperation("erase_failed", "W25Q32 erase failed", false);
    return SendJson(connection, 500U, "{\"error\":\"erase_failed\"}", 24U);
  }

  OtaService_BeginOperation(slot, "uploading");
  while (offset < imageSize)
  {
    size_t received = 0U;
    uint32_t remaining = imageSize - offset;
    uint16_t want = (remaining > UPLOAD_CHUNK_SIZE) ? (uint16_t)UPLOAD_CHUNK_SIZE : (uint16_t)remaining;
    error_t readError = httpReadStream(connection, chunk, want, &received, HTTP_FLAG_WAIT_ALL);
    /* Test_Ethernet_Cyclone's proven-working upload handler tolerates
       ERROR_END_OF_STREAM here (CycloneTCP can legitimately report it once
       the declared Content-Length is fully consumed) and only treats any
       other non-NO_ERROR code as fatal; this handler previously rejected
       ERROR_END_OF_STREAM too, which looked like the cause of uploads
       failing partway through regardless of file size. */
    if (readError != NO_ERROR && readError != ERROR_END_OF_STREAM)
    {
      OtaService_EndOperation("upload_failed", "connection read error", false);
      return SendJson(connection, 400U, "{\"error\":\"upload_read_failed\"}", 30U);
    }
    if (received == 0U)
    {
      break;
    }
    status = OtaWorkflow_WriteChunk(slot, offset, chunk, (uint16_t)received);
    if (status != OTA_WORKFLOW_OK)
    {
      OtaService_EndOperation("upload_failed", "W25Q32 program/read-back failed", false);
      return SendJson(connection, 500U, "{\"error\":\"program_failed\"}", 26U);
    }
    offset += received;
    OtaService_UpdateProgress(offset, imageSize);
    /* The whole request runs on the single defaultTask, so the main loop's
       Clr_WDT toggle cannot run until this handler returns - service it
       here too in case a slow client stretches the upload out. */
    HAL_GPIO_TogglePin(Clr_WDT_GPIO_Port, Clr_WDT_Pin);
  }

  if (offset != imageSize)
  {
    OtaService_EndOperation("upload_failed", "stream ended before declared size", false);
    return SendJson(connection, 400U, "{\"error\":\"upload_ended_early\"}", 30U);
  }

  OtaService_BeginOperation(slot, "verifying");
  status = OtaWorkflow_FinishUpload(slot, imageSize, expectedCrc, major, minor, patch, buildId);
  if (status == OTA_WORKFLOW_CRC_MISMATCH)
  {
    OtaService_EndOperation("crc_mismatch", "computed CRC did not match declared CRC", false);
    return SendJson(connection, 422U, "{\"error\":\"crc_mismatch\"}", 24U);
  }
  if (status != OTA_WORKFLOW_OK)
  {
    OtaService_EndOperation("verify_failed", "manifest program/read-back failed", false);
    return SendJson(connection, 500U, "{\"error\":\"manifest_write_failed\"}", 33U);
  }
  OtaService_EndOperation("valid", "slot verified and marked VALID", true);
  length = (size_t)snprintf(body, sizeof(body),
    "{\"result\":\"ok\",\"slot\":\"%c\",\"size\":%lu,\"crc\":\"0x%08lX\"}",
    (slot == OTA_SLOT_A) ? 'A' : 'B', (unsigned long)imageSize, (unsigned long)expectedCrc);
  return SendJson(connection, 200U, body, length);
}

static error_t HandleOtaInstall(HttpConnection *connection)
{
  char slotParam[4];
  OtaSlot slot;
  char body[96];
  size_t length;
  const char *queryString = connection->request.queryString;

  if (strcasecmp(connection->request.method, "POST")) return SendMethodNotAllowed(connection);
  if (!RequireCsrf(connection, queryString)) return SendUnauthorized(connection);
  if (!QueryParam(queryString, "slot", slotParam, sizeof(slotParam)))
  {
    return SendBadRequest(connection, "missing_slot");
  }
  if (!ParseSlot(slotParam, &slot))
  {
    return SendBadRequest(connection, "invalid_slot");
  }

  length = (size_t)snprintf(body, sizeof(body),
    "{\"result\":\"accepted\",\"detail\":\"writing boot request and restarting\"}");
  SendJson(connection, 202U, body, length);
  osDelayTask(100U);
  /* Does not return on success -- the bootloader takes over on next boot. */
  OtaWorkflow_RequestInstallAndReset(slot);
  return NO_ERROR;
}

static error_t RequestCallback(HttpConnection *connection, const char_t *uri)
{
  char body[768];
  size_t length;

  if(!strcasecmp(uri, "/api/current"))
  {
    if(strcasecmp(connection->request.method, "GET")) return SendMethodNotAllowed(connection);
    length = (size_t)snprintf(body, sizeof(body),
      "{\"MasterNode\":{\"id\":\"IOT-GATEWAY\",\"temperatureC\":null,"
      "\"humidityPct\":null,\"timestampUtc\":null,\"state\":\"starting\"},"
      "\"SensorNodes\":[],\"WiredSensors\":[]}");
    return SendJson(connection, 200U, body, length);
  }

  if(!strcasecmp(uri, "/api/system"))
  {
    NetInterface *interface = connection->socket->interface;
    Ipv4Addr address;
    char ip[16];
    (void)ipv4GetHostAddr(interface, &address);
    ipv4AddrToString(address, ip);
    if(strcasecmp(connection->request.method, "GET")) return SendMethodNotAllowed(connection);
    length = (size_t)snprintf(body, sizeof(body),
      "{\"application\":\"IOT Gateway Main APP\",\"apiVersion\":1,"
      "\"uptimeMs\":%lu,\"ethernet\":{\"link\":%s,\"ip\":\"%s\"},"
      "\"boot\":{\"appAddress\":\"0x08010000\",\"bootloaderReservedKiB\":64}}",
      (unsigned long)osGetSystemTime(), interface->linkState ? "true" : "false", ip);
    return SendJson(connection, 200U, body, length);
  }

  if(!strcasecmp(uri, "/api/ota/status"))
  {
    OtaStatusSnapshot ota;
    const char *state;
    if(strcasecmp(connection->request.method, "GET")) return SendMethodNotAllowed(connection);
    OtaService_GetStatus(&ota);
    state = (ota.state == OTA_RUNTIME_READY) ? "ready" :
            (ota.state == OTA_RUNTIME_BUSY) ? "busy" :
            (ota.state == OTA_RUNTIME_FAULT) ? "fault" : "unavailable";
    length = (size_t)snprintf(body, sizeof(body),
      "{\"state\":\"%s\",\"flashPresent\":%s,\"jedecId\":\"%06lX\","
      "\"selectedSlot\":\"%c\",\"phase\":\"%s\",\"completedBytes\":%lu,"
      "\"totalBytes\":%lu,\"writeEnabled\":true,\"detail\":\"%s\"}",
      state, ota.flashPresent ? "true" : "false", (unsigned long)ota.jedecId,
      ota.selectedSlot == OTA_SLOT_A ? 'A' : 'B', ota.phase,
      (unsigned long)ota.completedBytes, (unsigned long)ota.totalBytes, ota.detail);
    return SendJson(connection, 200U, body, length);
  }

  if(!strcasecmp(uri, "/api/ota/slots"))
  {
    OtaManifestSummary slotA, slotB;
    const char *nameA, *nameB;
    if(strcasecmp(connection->request.method, "GET")) return SendMethodNotAllowed(connection);
    OtaWorkflow_ReadManifestSummary(OTA_SLOT_A, &slotA);
    OtaWorkflow_ReadManifestSummary(OTA_SLOT_B, &slotB);
    nameA = !slotA.hasManifest ? "EMPTY" : (slotA.state == 0xFFFFFFFCUL) ? "VALID" :
            (slotA.state == 0xFFFFFFFEUL) ? "WRITING" : "INVALID";
    nameB = !slotB.hasManifest ? "EMPTY" : (slotB.state == 0xFFFFFFFCUL) ? "VALID" :
            (slotB.state == 0xFFFFFFFEUL) ? "WRITING" : "INVALID";
    length = (size_t)snprintf(body, sizeof(body),
      "{\"slotA\":{\"state\":\"%s\",\"version\":\"%u.%u.%u\",\"size\":%lu,\"crc\":\"0x%08lX\"},"
      "\"slotB\":{\"state\":\"%s\",\"version\":\"%u.%u.%u\",\"size\":%lu,\"crc\":\"0x%08lX\"}}",
      nameA, slotA.major, slotA.minor, slotA.patch, (unsigned long)slotA.imageSize, (unsigned long)slotA.imageCrc,
      nameB, slotB.major, slotB.minor, slotB.patch, (unsigned long)slotB.imageSize, (unsigned long)slotB.imageCrc);
    return SendJson(connection, 200U, body, length);
  }

  if(!strcasecmp(uri, "/api/auth/login")) return HandleLogin(connection);
  if(!strcasecmp(uri, "/api/auth/logout")) return HandleLogout(connection);
  if(!strcasecmp(uri, "/api/auth/status")) return HandleAuthStatus(connection);

  if(!strcasecmp(uri, "/api/ota/upload"))
  {
    if (!RequireSession(connection)) return SendUnauthorized(connection);
    return HandleOtaUpload(connection);
  }
  if(!strcasecmp(uri, "/api/ota/install"))
  {
    if (!RequireSession(connection)) return SendUnauthorized(connection);
    return HandleOtaInstall(connection);
  }

  if(!strncasecmp(uri, "/api/ota/", 9U))
  {
    static const char bodyLocked[] = "{\"error\":\"not_found\"}";
    return SendJson(connection, 404U, bodyLocked, sizeof(bodyLocked) - 1U);
  }

  return ERROR_NOT_FOUND;
}

error_t HttpService_Start(NetInterface *interface)
{
  HttpServerSettings settings;
  error_t error;
  httpServerGetDefaultSettings(&settings);
  settings.interface = interface;
  settings.port = HTTP_PORT;
  settings.backlog = APP_HTTP_CONNECTIONS;
  settings.maxConnections = APP_HTTP_CONNECTIONS;
  settings.connections = connections;
  /* rc.exe encodes resource names flat (no "www/" prefix) regardless of the
     source folder name passed to it - see docs/validation notes. "/www/"
     here made resGetData look for a nonexistent "www" subdirectory in the
     compiled resource tree, 404ing every static file. */
  strcpy(settings.rootDirectory, "/");
  strcpy(settings.defaultDocument, "index.html");
  settings.requestCallback = RequestCallback;
  error = httpServerInit(&serverContext, &settings);
  if(error) return error;
  return httpServerStart(&serverContext);
}
