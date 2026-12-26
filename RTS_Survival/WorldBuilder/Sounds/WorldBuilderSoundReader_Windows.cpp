// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundReaderParts.h"

#if PLATFORM_WINDOWS

#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Microsoft/COMPointer.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shobjidl.h>
#include "Windows/HideWindowsPlatformTypes.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundReaderWindows"

namespace WorldBuilderSoundReaderWindowsPrivate
{
	using namespace WorldBuilderSoundReaderParts;
	using WorldBuilderSoundReader::FResult;

	constexpr DWORD AudioStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
	constexpr DWORD AllStreams = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
	constexpr int32 FloatBits = 32;
	constexpr int32 PcmBits = 16;
	constexpr DWORD MaxSampleBytes = 16u * 1024 * 1024;
	constexpr int32 MaxEmptyReads = 4096;
	constexpr GUID SoundFolderId = {0xed7086f0, 0x7d7a, 0x427b, {0xa8, 0x96, 0x59, 0x80, 0x91, 0x0c, 0xb4, 0x75}};

	struct FOutputFormat
	{
		FFormat Format;
		EEncoding Encoding = EEncoding::Float32;

		bool operator==(const FOutputFormat& Other) const = default;
	};

	struct FFileHint
	{
		const TCHAR* Name;
		const TCHAR* ContentType;
	};

	constexpr FFileHint FileHints[] =
	{
		{nullptr, nullptr},
		{TEXT("sound.wav"), TEXT("audio/wav")},
		{TEXT("sound.flac"), TEXT("audio/flac")},
		{TEXT("sound.m4a"), TEXT("audio/mp4")},
		{TEXT("sound.wma"), TEXT("audio/x-ms-wma")},
		{TEXT("sound.aac"), TEXT("audio/aac")},
		{TEXT("sound.mp3"), TEXT("audio/mpeg")}
	};
	static_assert(UE_ARRAY_COUNT(FileHints) == static_cast<int32>(EWindowsAudioType::Mp3) + 1);

	FResult MediaFailure(const FText& Error)
	{
		FResult Result;
		Result.Error = Error;
		return Result;
	}

	FResult CannotDecode()
	{
		return MediaFailure(LOCTEXT("CannotDecode", "Windows could not read the audio in this file."));
	}

	HRESULT OpenByteStream(const FString& Path, const FFileHint& Hint, IMFSourceReader** Out)
	{
		TComPtr<IMFByteStream> Stream;
		const HRESULT Opened = MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, *Path, &Stream);
		if (FAILED(Opened))
		{
			return Opened;
		}
		TComPtr<IMFAttributes> Attributes;
		if (SUCCEEDED(Stream->QueryInterface(IID_PPV_ARGS(&Attributes))))
		{
			const HRESULT SetType = Attributes->SetString(MF_BYTESTREAM_CONTENT_TYPE, Hint.ContentType);
			if (FAILED(SetType))
			{
				return SetType;
			}
			// Some Windows handlers register by extension rather than media type.
			const HRESULT SetName = Attributes->SetString(MF_BYTESTREAM_ORIGIN_NAME, Hint.Name);
			if (FAILED(SetName))
			{
				return SetName;
			}
		}
		return MFCreateSourceReaderFromByteStream(Stream.Get(), nullptr, Out);
	}

	HRESULT OpenReader(const FString& Path, const EWindowsAudioType Type, TComPtr<IMFSourceReader>& Out)
	{
		if (Type != EWindowsAudioType::Unknown)
		{
			const HRESULT Opened = OpenByteStream(Path, FileHints[static_cast<uint8>(Type)], &Out);
			if (SUCCEEDED(Opened))
			{
				return Opened;
			}
			Out.Attach(nullptr);
		}
		return MFCreateSourceReaderFromURL(*Path, nullptr, &Out);
	}

	bool SelectEncoding(IMFSourceReader& Reader, const GUID& Subtype, const UINT32 Bits)
	{
		TComPtr<IMFMediaType> Type;
		return SUCCEEDED(MFCreateMediaType(&Type))
			&& SUCCEEDED(Type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
			&& SUCCEEDED(Type->SetGUID(MF_MT_SUBTYPE, Subtype))
			&& SUCCEEDED(Type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, Bits))
			&& SUCCEEDED(Reader.SetCurrentMediaType(AudioStream, nullptr, Type.Get()));
	}

	bool ReadFormat(IMFSourceReader& Reader, FOutputFormat& Out)
	{
		TComPtr<IMFMediaType> Type;
		UINT32 Rate = 0;
		UINT32 Channels = 0;
		UINT32 Bits = 0;
		GUID Subtype = {};
		if (FAILED(Reader.GetCurrentMediaType(AudioStream, &Type))
			|| FAILED(Type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &Rate))
			|| FAILED(Type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &Channels))
			|| FAILED(Type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &Bits))
			|| FAILED(Type->GetGUID(MF_MT_SUBTYPE, &Subtype)) || Rate > MaxRate || Channels > MaxInputChannels)
		{
			return false;
		}
		if (Subtype == MFAudioFormat_Float && Bits == FloatBits)
		{
			Out.Encoding = EEncoding::Float32;
		}
		else if (Subtype == MFAudioFormat_PCM && Bits == PcmBits)
		{
			Out.Encoding = EEncoding::Signed16;
		}
		else
		{
			return false;
		}
		UINT32 ChannelMask = 0;
		Type->GetUINT32(MF_MT_AUDIO_CHANNEL_MASK, &ChannelMask);
		Out.Format = FFormat{static_cast<int32>(Rate), static_cast<int32>(Channels), ChannelMask};
		return Out.Format.GetIsSupported();
	}

	bool AppendSample(IMFSample& Sample, const FOutputFormat& Format, FConverter& Converter, bool& bIsCutOff, bool& bHasData)
	{
		DWORD Total = 0;
		if (FAILED(Sample.GetTotalLength(&Total)) || Total > MaxSampleBytes)
		{
			return false;
		}
		if (Total == 0)
		{
			return true;
		}
		TComPtr<IMFMediaBuffer> Buffer;
		if (FAILED(Sample.ConvertToContiguousBuffer(&Buffer)))
		{
			return false;
		}
		uint8* Data = nullptr;
		DWORD Capacity = 0;
		DWORD Bytes = 0;
		if (FAILED(Buffer->Lock(&Data, &Capacity, &Bytes)))
		{
			return false;
		}
		const DWORD FrameBytes = Format.Format.Channels * GetBytesPerSample(Format.Encoding);
		const bool bValid = Data != nullptr && Bytes == Total && Bytes <= Capacity && Bytes % FrameBytes == 0;
		if (bValid)
		{
			bIsCutOff = not Converter.AppendPcm(Data, static_cast<int32>(Bytes / FrameBytes), Format.Encoding);
			bHasData = true;
		}
		return SUCCEEDED(Buffer->Unlock()) && bValid;
	}

	bool UpdateFormat(IMFSourceReader& Reader, const DWORD Flags, FOutputFormat& Format, TOptional<FConverter>& Converter,
	                  FWorldBuilderSamples& Out)
	{
		if ((Flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) == 0)
		{
			return true;
		}
		FOutputFormat NewFormat;
		if (not ReadFormat(Reader, NewFormat))
		{
			return false;
		}
		if (NewFormat.Format != Format.Format)
		{
			Converter->Finish();
			Converter.Emplace(NewFormat.Format, Out);
		}
		Format = NewFormat;
		return true;
	}

	bool ReadSamples(IMFSourceReader& Reader, FOutputFormat Format, FResult& Out)
	{
		TOptional<FConverter> Converter;
		Converter.Emplace(Format.Format, Out.Samples);
		int32 EmptyReads = 0;
		while (not Out.bIsCutOff)
		{
			TComPtr<IMFSample> Sample;
			DWORD Flags = 0;
			const HRESULT Status = Reader.ReadSample(AudioStream, 0, nullptr, &Flags, nullptr, &Sample);
			if (FAILED(Status) || (Flags & MF_SOURCE_READERF_ERROR) != 0 || not UpdateFormat(Reader, Flags, Format, Converter, Out.Samples))
			{
				return false;
			}
			bool bHasData = false;
			if (Sample && not AppendSample(*Sample.Get(), Format, Converter.GetValue(), Out.bIsCutOff, bHasData))
			{
				return false;
			}
			if ((Flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
			{
				break;
			}
			EmptyReads = bHasData ? 0 : EmptyReads + 1;
			if (EmptyReads >= MaxEmptyReads)
			{
				return false;
			}
		}
		Converter->Finish();
		return not Out.Samples.Samples.IsEmpty();
	}

	FResult Decode(const FString& Path, const EWindowsAudioType Type)
	{
		TComPtr<IMFSourceReader> Reader;
		FOutputFormat Format;
		if (FAILED(OpenReader(Path, Type, Reader)) || FAILED(Reader->SetStreamSelection(AllStreams, false))
			|| FAILED(Reader->SetStreamSelection(AudioStream, true)))
		{
			return CannotDecode();
		}
		const bool bFloat = SelectEncoding(*Reader.Get(), MFAudioFormat_Float, FloatBits) && ReadFormat(*Reader.Get(), Format);
		if (not bFloat && (not SelectEncoding(*Reader.Get(), MFAudioFormat_PCM, PcmBits) || not ReadFormat(*Reader.Get(), Format)))
		{
			return CannotDecode();
		}
		FResult Result;
		if (not ReadSamples(*Reader.Get(), Format, Result))
		{
			return CannotDecode();
		}
		return Result;
	}

	bool ConfigureDialog(IFileOpenDialog& Dialog)
	{
		TArray<FString> Patterns;
		for (const FString& Extension : WorldBuilderSoundReader::GetExtensions())
		{
			Patterns.Add(TEXT("*.") + Extension);
		}
		const FString SoundPattern = FString::Join(Patterns, TEXT(";"));
		const FString SoundLabel = LOCTEXT("SoundsFilter", "Sounds").ToString();
		const FString AllLabel = LOCTEXT("AllFilesFilter", "All files").ToString();
		const COMDLG_FILTERSPEC Filters[] = {{*SoundLabel, *SoundPattern}, {*AllLabel, TEXT("*.*")}};
		FILEOPENDIALOGOPTIONS Options = 0;
		return SUCCEEDED(Dialog.GetOptions(&Options))
			&& SUCCEEDED(Dialog.SetOptions(Options | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST))
			&& SUCCEEDED(Dialog.SetClientGuid(SoundFolderId))
			&& SUCCEEDED(Dialog.SetTitle(*LOCTEXT("DialogTitle", "Choose sounds").ToString()))
			&& SUCCEEDED(Dialog.SetFileTypes(UE_ARRAY_COUNT(Filters), Filters));
	}

	void AddDialogPath(IShellItemArray& Items, const DWORD Index, TArray<FString>& Out)
	{
		TComPtr<IShellItem> Item;
		if (FAILED(Items.GetItemAt(Index, &Item)))
		{
			return;
		}
		PWSTR Path = nullptr;
		const HRESULT Status = Item->GetDisplayName(SIGDN_FILESYSPATH, &Path);
		ON_SCOPE_EXIT
		{
			::CoTaskMemFree(Path);
		};
		if (SUCCEEDED(Status) && Path != nullptr)
		{
			Out.Emplace(Path);
		}
	}

	TArray<FString> GetDialogPaths(IFileOpenDialog& Dialog)
	{
		TComPtr<IShellItemArray> Items;
		DWORD Count = 0;
		if (FAILED(Dialog.GetResults(&Items)) || FAILED(Items->GetCount(&Count)))
		{
			return {};
		}
		TArray<FString> Paths;
		for (DWORD Index = 0; Index < Count; ++Index)
		{
			AddDialogPath(*Items.Get(), Index, Paths);
		}
		return Paths;
	}
}

namespace WorldBuilderSoundReaderParts
{
	using namespace WorldBuilderSoundReaderWindowsPrivate;

	WorldBuilderSoundReader::FResult ReadWithWindows(const FString& FilePath, const EWindowsAudioType Type)
	{
		const HMODULE Platform = ::LoadLibraryExW(TEXT("mfplat.dll"), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		const HMODULE ReadWrite = ::LoadLibraryExW(TEXT("mfreadwrite.dll"), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		ON_SCOPE_EXIT
		{
			if (ReadWrite != nullptr)
			{
				::FreeLibrary(ReadWrite);
			}
			if (Platform != nullptr)
			{
				::FreeLibrary(Platform);
			}
		};
		if (Platform == nullptr || ReadWrite == nullptr)
		{
			return MediaFailure(LOCTEXT("MissingMediaFoundation", "Windows Media Foundation is missing."));
		}
		const HRESULT Com = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		if (FAILED(Com) && Com != RPC_E_CHANGED_MODE)
		{
			return CannotDecode();
		}
		ON_SCOPE_EXIT
		{
			if (SUCCEEDED(Com))
			{
				::CoUninitialize();
			}
		};
		if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL)))
		{
			return CannotDecode();
		}
		ON_SCOPE_EXIT
		{
			MFShutdown();
		};
		FString NativePath = FPaths::ConvertRelativePathToFull(FilePath);
		FPaths::MakePlatformFilename(NativePath);
		return Decode(NativePath, Type);
	}

	TArray<FString> ChooseWindowsSounds(const void* Owner)
	{
		const HRESULT Com = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
		if (FAILED(Com))
		{
			return {};
		}
		ON_SCOPE_EXIT
		{
			::CoUninitialize();
		};
		TComPtr<IFileOpenDialog> Dialog;
		if (FAILED(::CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog)))
			|| not ConfigureDialog(*Dialog.Get()) || FAILED(Dialog->Show(static_cast<HWND>(const_cast<void*>(Owner)))))
		{
			return {};
		}
		return GetDialogPaths(*Dialog.Get());
	}
}

#undef LOCTEXT_NAMESPACE

#else

#define LOCTEXT_NAMESPACE "WorldBuilderSoundReaderOther"

WorldBuilderSoundReader::FResult WorldBuilderSoundReaderParts::ReadWithWindows(const FString&, const EWindowsAudioType)
{
	WorldBuilderSoundReader::FResult Result;
	Result.Error = LOCTEXT("Unavailable", "This sound format is unavailable on this device.");
	return Result;
}

TArray<FString> WorldBuilderSoundReaderParts::ChooseWindowsSounds(const void*)
{
	return {};
}

#undef LOCTEXT_NAMESPACE

#endif
