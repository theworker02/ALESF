#define NOMINMAX
#include "civic_sentinel/runtime/stop_director.hpp"
#include <fstream>
#include <iostream>
#include <sapi.h>
#include <windows.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;

// Example offline Windows voice provider. No text or samples leave the machine.
std::vector<float> render(std::string_view text, Voice settings,
                          unsigned rate) {
  ComPtr<ISpVoice> voice;
  ComPtr<ISpStream> stream;
  ComPtr<IStream> data;
  WAVEFORMATEX fmt{WAVE_FORMAT_PCM, 1, rate, rate * 2, 2, 16, 0};
  if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&voice))) ||
      FAILED(CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&stream))) ||
      FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &data)) ||
      FAILED(stream->SetBaseStream(data.Get(), SPDFID_WaveFormatEx, &fmt)) ||
      FAILED(voice->SetOutput(stream.Get(), FALSE)) ||
      FAILED(voice->SetRate(
          static_cast<long>(std::round(10 * std::log2(settings.rate))))))
    return {};
  auto n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                               static_cast<int>(text.size()), nullptr, 0);
  if (!n)
    return {};
  std::wstring line(n, L' ');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                      static_cast<int>(text.size()), line.data(), n);
  // Escape text before placing it inside the single SAPI pitch element.
  std::wstring escaped;
  for (wchar_t ch : line) {
    if (ch == L'&')
      escaped += L"&amp;";
    else if (ch == L'<')
      escaped += L"&lt;";
    else if (ch == L'>')
      escaped += L"&gt;";
    else
      escaped += ch;
  }
  auto markup = L"<pitch absmiddle=\"" +
                std::to_wstring(std::lround(settings.semitones)) + L"\">" +
                escaped + L"</pitch>";
  if (FAILED(
          voice->Speak(markup.c_str(), SPF_IS_XML | SPF_PARSE_SAPI, nullptr)))
    return {};
  STATSTG stat{};
  if (FAILED(data->Stat(&stat, STATFLAG_NONAME)) ||
      stat.cbSize.QuadPart > rate * 120 || stat.cbSize.LowPart % 2 ||
      FAILED(data->Seek({}, STREAM_SEEK_SET, nullptr)))
    return {};
  std::vector<short> pcm(stat.cbSize.LowPart / 2);
  ULONG read{};
  if (FAILED(data->Read(pcm.data(), stat.cbSize.LowPart, &read)) ||
      read != stat.cbSize.LowPart)
    return {};
  std::vector<float> out;
  for (auto sample : pcm)
    out.push_back(sample / 32768.f);
  return out;
}
int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "Usage: dispatch_voice <output.wav>\n";
    return 1;
  }
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return 2;
  InMemoryPersistence db;
  Simulation city(db);
  StopDirector director(city, "sample", "Seven");
  auto clip = director.speak(State::LE_TRAFFIC_FOLLOW_OBSERVED,
                             {{"unit_id", "Unit Seven"},
                              {"direction", "north"},
                              {"street", "Market Street"}},
                             .4, 22050, render, 0);
  CoUninitialize();
  if (!clip) {
    std::cerr << "No usable SAPI voice or output stream.\n";
    return 3;
  }
  std::ofstream file(argv[1], std::ios::binary);
  auto write = [&](unsigned value, int bytes = 4) {
    file.write(reinterpret_cast<const char *>(&value), bytes);
  };
  unsigned bytes = unsigned(clip->pcm.size()) * 2;
  file << "RIFF";
  write(36 + bytes);
  file << "WAVEfmt ";
  write(16);
  write(1, 2);
  write(1, 2);
  write(22050);
  write(44100);
  write(2, 2);
  write(16, 2);
  file << "data";
  write(bytes);
  for (float x : clip->pcm)
    write(static_cast<unsigned short>(static_cast<short>(x * 32767.f)), 2);
  file.close();
  std::cout << clip->line.text << " (" << clip->pcm.size() << " samples)\n";
  return file ? 0 : 4;
}
