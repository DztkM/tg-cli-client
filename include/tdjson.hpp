#pragma once

// C interface of the tdjson library (TDLib), see td/telegram/td_json_client.h.
// The official header needs tdjson_export.h, which is generated when TDLib is built
// and is missing from the NuGet package, so the declarations live here.
// x64 has a single calling convention, so __declspec(dllimport) is not needed.
extern "C" {
int td_create_client_id();
void td_send(int client_id, const char* request);

// the returned pointer is valid until the next td_receive call
const char* td_receive(double timeout);

// the returned pointer is valid until the next td_execute call in this thread
const char* td_execute(const char* request);
}
