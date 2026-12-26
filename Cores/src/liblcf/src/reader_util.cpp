/*
 * This file is part of liblcf. Copyright (c) liblcf authors.
 * https://github.com/EasyRPG/liblcf - https://easyrpg.org
 *
 * liblcf is Free/Libre Open Source Software, released under the MIT License.
 * For the full copyright and license information, please view the COPYING
 * file that was distributed with this source code.
 */

#include "lcf/config.h"
#include "lcf/scope_guard.h"

#if LCF_SUPPORT_ICU == 1
#   include <unicode/ucsdet.h>
#   include <unicode/ucnv.h>
#   include <unicode/normalizer2.h>
#   include <unicode/ustring.h>
#elif LCF_SUPPORT_ICU == 2
#	ifndef _WIN32
#		error "icu.h only supported on Windows"
#	endif
#	include <icu.h>
#endif

#ifdef __APPLE__
// Starkade: Apple's libicucore exports ucsdet_* and unorm2_getNFKCInstance only as private API (App Store
// ITMS-90338), so detection and normalization go through CoreFoundation; conversion still uses public ucnv_*.
#   include <CoreFoundation/CoreFoundation.h>
#endif

#ifdef _WIN32
#   include <windows.h>
#else
#   include <locale>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

#include "lcf/encoder.h"
#include "lcf/inireader.h"
#include "lcf/ldb/reader.h"
#include "lcf/reader_util.h"
#include "log.h"

namespace lcf {

namespace ReaderUtil {
}

std::string ReaderUtil::CodepageToEncoding(int codepage) {
	if (codepage == 0)
		return {};

	if (codepage == 932) {
		return "ibm-943_P15A-2003";
	}
	if (codepage == 949) {
		return "windows-949-2000";
	}

	return "windows-" + std::to_string(codepage);
}

std::string ReaderUtil::DetectEncoding(lcf::rpg::Database& db) {
	std::vector<std::string> encodings = DetectEncodings(db);

	if (encodings.empty()) {
		return {};
	}

	return encodings.front();
}

std::vector<std::string> ReaderUtil::DetectEncodings(lcf::rpg::Database& db) {
#if LCF_SUPPORT_ICU
	std::ostringstream text;

	auto append = [](const auto& s) {
		return ToString(s) + " ";
	};

	lcf::rpg::ForEachString(db.system, [&](const auto& val, const auto&) {
		text << append(val);
	});

	// Cannot use ForEachString here for Terms:
	// Too much untranslated garbage data in there, even in default database
	for (const auto& s: {
		db.terms.menu_save,
		db.terms.menu_quit,
		db.terms.new_game,
		db.terms.load_game,
		db.terms.exit_game,
		db.terms.status,
		db.terms.row,
		db.terms.order,
		db.terms.wait_on,
		db.terms.wait_off,
		db.terms.level,
		db.terms.health_points,
		db.terms.spirit_points,
		db.terms.normal_status,
		db.terms.sp_cost,
		db.terms.attack,
		db.terms.defense,
		db.terms.spirit,
		db.terms.agility,
		db.terms.weapon,
		db.terms.shield,
		db.terms.armor,
		db.terms.helmet,
		db.terms.accessory,
		db.terms.save_game_message,
		db.terms.load_game_message,
		db.terms.exit_game_message,
		db.terms.file,
		db.terms.yes,
		db.terms.no
	}) {
		text << append(s);
	}

	return ReaderUtil::DetectEncodings(text.str());
#else
	return {"windows-1252"};
#endif
}

std::string ReaderUtil::DetectEncoding(std::string_view string) {
	std::vector<std::string> encodings = DetectEncodings(string);

	if (encodings.empty()) {
		return {};
	}

	return encodings.front();
}

#ifdef __APPLE__
namespace {
// How much of the text decodes, in one encoding, to characters of the script that encoding is for (-1: invalid).
double ScriptShare(std::string_view s, CFStringEncoding enc, bool (*in_script)(UniChar)) {
	CFStringRef str = CFStringCreateWithBytes(nullptr, (const UInt8*)s.data(), s.size(), enc, false);
	if (!str) return -1;
	CFIndex n = CFStringGetLength(str), hits = 0, letters = 0;
	for (CFIndex i = 0; i < n; ++i) {
		UniChar c = CFStringGetCharacterAtIndex(str, i);
		if (c < 0x80) continue;
		++letters; if (in_script(c)) ++hits;
	}
	CFRelease(str);
	return letters ? double(hits) / letters : 0;
}
double IsolatedHighBytes(std::string_view s) {
	size_t high = 0, alone = 0;
	for (size_t i = 0; i < s.size(); ++i) {
		if ((unsigned char)s[i] < 0x80) continue;
		++high;
		if ((i == 0 || (unsigned char)s[i - 1] < 0x80) && (i + 1 == s.size() || (unsigned char)s[i + 1] < 0x80)) ++alone;
	}
	return high ? double(alone) / high : 0;
}
bool Kana(UniChar c) { return c >= 0x3040 && c <= 0x30FF; }
bool JapaneseText(UniChar c) { return (c >= 0x3000 && c <= 0x30FF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xFF00 && c <= 0xFFEF); }
bool Hangul(UniChar c) { return c >= 0xAC00 && c <= 0xD7AF; }
bool Han(UniChar c) { return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF00 && c <= 0xFFEF); }
bool Cyrillic(UniChar c) { return c >= 0x0400 && c <= 0x04FF; }
bool Latin(UniChar c) { return c >= 0x00C0 && c <= 0x024F; }
}

// Most likely first, in the encodings the ICU detector's results were mapped to below.
std::vector<std::string> ReaderUtil::DetectEncodings(std::string_view string) {
	std::vector<std::string> encodings;
	if (string.empty()) return encodings;
	struct Candidate { const char* name; double share; };
	std::vector<Candidate> found = {
		{"ibm-943_P15A-2003", ScriptShare(string, kCFStringEncodingDOSJapanese, Kana) > 0.1 ? 2.0 : -1}, // kana: Japanese
		// Scored in the EUC forms (both bytes >= 0xA1), which Shift-JIS and Western text rarely pass as.
		{"windows-949-2000", ScriptShare(string, kCFStringEncodingEUC_KR, Hangul)},
		{"windows-936-2000", ScriptShare(string, kCFStringEncodingEUC_CN, Han)},
		{"ibm-943_P15A-2003", ScriptShare(string, kCFStringEncodingDOSJapanese, JapaneseText)},
		{"ibm-5347_P100-1998", ScriptShare(string, kCFStringEncodingWindowsCyrillic, Cyrillic)},
		// Accented letters between plain ones (Western) rather than runs of high bytes (CJK, Cyrillic).
		{"ibm-5348_P100-1997", IsolatedHighBytes(string) > 0.6 ? 3.0 : ScriptShare(string, kCFStringEncodingWindowsLatin1, Latin)},
	};
	std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.share > b.share; });
	for (auto& c : found) {
		if (c.share > 0.5 && std::find(encodings.begin(), encodings.end(), c.name) == encodings.end()) encodings.emplace_back(c.name);
	}
	if (encodings.empty()) encodings.emplace_back("ibm-5348_P100-1997"); // plain ASCII, or nothing fit: Western
	return encodings;
}
#else
std::vector<std::string> ReaderUtil::DetectEncodings(std::string_view string) {
	std::vector<std::string> encodings;
#if LCF_SUPPORT_ICU
	if (!string.empty()) {
		UErrorCode status = U_ZERO_ERROR;
		UCharsetDetector* detector = ucsdet_open(&status);

		auto s = std::string(string);

		int confidence = 0;
		int32_t matches_count;
		const UCharsetMatch** matches = nullptr;

		while (true) {
			ucsdet_setText(detector, s.c_str(), s.length(), &status);
			matches = ucsdet_detectAll(detector, &matches_count, &status);

			if (!matches || matches_count < 1) {
				break;
			}

			confidence = ucsdet_getConfidence(matches[0], &status);

			if (confidence > 70 || s.length() > 100) {
				break;
			}

			// Concatenating the string to itself increases the confidence (for short strings)
			s += s;
		}

		if (matches != nullptr) {
			// Collect all candidates, most confident comes first

			for (int i = 0; i < matches_count; ++i) {
				std::string encoding = ucsdet_getName(matches[i], &status);

				// Fixes to ensure proper Windows encodings
				if (encoding == "Shift_JIS") {
					encodings.emplace_back("ibm-943_P15A-2003"); // Japanese with \ as backslash
				} else if (encoding == "EUC-KR") {
					encodings.emplace_back("windows-949-2000"); // Korean with \ as backlash
				} else if (encoding == "GB18030") {
					encodings.emplace_back("windows-936-2000"); // Simplified Chinese
				} else if (encoding == "ISO-8859-1" || encoding == "windows-1252") {
					encodings.emplace_back("ibm-5348_P100-1997"); // Occidental with Euro
				} else if (encoding == "ISO-8859-2" || encoding == "windows-1250") {
					encodings.emplace_back("ibm-5346_P100-1998"); // Central Europe with Euro
				} else if (encoding == "ISO-8859-5" || encoding == "windows-1251") {
					encodings.emplace_back("ibm-5347_P100-1998"); // Cyrillic with Euro
				} else if (encoding == "ISO-8859-6" || encoding == "windows-1256") {
					encodings.emplace_back("ibm-9448_X100-2005"); // Arabic with Euro + 8 chars
				} else if (encoding == "ISO-8859-7" || encoding == "windows-1253") {
					encodings.emplace_back("ibm-5349_P100-1998"); // Greek with Euro
				} else if (encoding == "ISO-8859-8" || encoding == "windows-1255") {
					encodings.emplace_back("ibm-9447_P100-2002"); // Hebrew with Euro
				} else if (encoding == "UTF-16BE" || encoding == "UTF-16LE") {
					// ignore encodings that are obviously wrong
				} else {
					encodings.push_back(encoding);
				}
			}
		}
		ucsdet_close(detector);
	}
#else
	encodings.push_back("windows-1252");
#endif

	return encodings;
}
#endif // __APPLE__

std::string ReaderUtil::GetEncoding(std::string_view ini_file) {
#if LCF_SUPPORT_INI
	INIReader ini(ToString(ini_file));
	if (ini.ParseError() != -1) {
		auto encoding = ini.Get("EasyRPG", "Encoding", "");
		if (!encoding.empty()) {
			return ReaderUtil::CodepageToEncoding(atoi(std::string(encoding).c_str()));
		}
	}
#else
	Log::Warning("Could not get encoding from ini file, disabled in this liblcf build.");
#endif
	return {};
}

std::string ReaderUtil::GetEncoding(std::istream& filestream) {
#if LCF_SUPPORT_INI
	INIReader ini(filestream);
	if (ini.ParseError() != -1) {
		auto encoding = ini.Get("EasyRPG", "Encoding", "");
		if (!encoding.empty()) {
			return ReaderUtil::CodepageToEncoding(atoi(std::string(encoding).c_str()));
		}
	}
#else
	Log::Warning("Could not get encoding from ini file, disabled in this liblcf build.");
#endif
	return {};
}

std::string ReaderUtil::GetLocaleEncoding() {
#ifdef _WIN32
	int codepage = GetACP();
#elif __ANDROID__
	// No std::locale support in NDK
	// Doesn't really matter because the Android version auto-detects via ICU
	int codepage = 1252;
#else
	int codepage = 1252;

	std::locale loc = std::locale("");
	// Gets the language and culture part only
	std::string loc_full = loc.name().substr(0, loc.name().find_first_of("@."));
	// Gets the language part only
	std::string loc_lang = loc.name().substr(0, loc.name().find_first_of("_"));

	if      (loc_lang == "th")    codepage = 874;
	else if (loc_lang == "ja")    codepage = 932;
	else if (loc_full == "zh_CN" ||
	         loc_full == "zh_SG") codepage = 936;
	else if (loc_lang == "ko")    codepage = 949;
	else if (loc_full == "zh_TW" ||
	         loc_full == "zh_HK") codepage = 950;
	else if (loc_lang == "cs" ||
	         loc_lang == "hu" ||
	         loc_lang == "pl" ||
	         loc_lang == "ro" ||
	         loc_lang == "hr" ||
	         loc_lang == "sk" ||
	         loc_lang == "sl")    codepage = 1250;
	else if (loc_lang == "ru")    codepage = 1251;
	else if (loc_lang == "ca" ||
	         loc_lang == "da" ||
	         loc_lang == "de" ||
	         loc_lang == "en" ||
	         loc_lang == "es" ||
	         loc_lang == "fi" ||
	         loc_lang == "fr" ||
	         loc_lang == "it" ||
	         loc_lang == "nl" ||
	         loc_lang == "nb" ||
	         loc_lang == "pt" ||
	         loc_lang == "sv" ||
	         loc_lang == "eu")    codepage = 1252;
	else if (loc_lang == "el")    codepage = 1253;
	else if (loc_lang == "tr")    codepage = 1254;
	else if (loc_lang == "he")    codepage = 1255;
	else if (loc_lang == "ar")    codepage = 1256;
	else if (loc_lang == "et" ||
	         loc_lang == "lt" ||
	         loc_lang == "lv")    codepage = 1257;
	else if (loc_lang == "vi")    codepage = 1258;
#endif

	return CodepageToEncoding(codepage);
}

std::string ReaderUtil::Recode(std::string_view str_to_encode, std::string_view source_encoding) {
	lcf::Encoder enc(ToString(source_encoding));
	std::string out = ToString(str_to_encode);
	enc.Encode(out);
	return out;
}

std::string ReaderUtil::Normalize(std::string_view str) {
	if (str.empty()) {
		return {};
	}

#ifdef __APPLE__
	CFStringRef in = CFStringCreateWithBytes(nullptr, (const UInt8*)str.data(), str.size(), kCFStringEncodingUTF8, false);
	if (!in) {
		Log::Error("Normalize: \"%s\" isn't UTF-8", std::string(str).c_str());
		return std::string(str);
	}
	CFMutableStringRef m = CFStringCreateMutableCopy(nullptr, 0, in); CFRelease(in);
	CFStringLowercase(m, nullptr);
	CFStringNormalize(m, kCFStringNormalizationFormKC);
	CFIndex used = 0, n = CFStringGetLength(m);
	CFStringGetBytes(m, CFRangeMake(0, n), kCFStringEncodingUTF8, 0, false, nullptr, 0, &used);
	std::string out(used, '\0');
	CFStringGetBytes(m, CFRangeMake(0, n), kCFStringEncodingUTF8, 0, false, (UInt8*)out.data(), used, &used);
	CFRelease(m);
	return out;
#elif LCF_SUPPORT_ICU
	UErrorCode err = U_ZERO_ERROR;

	auto log_warning = [err, &str](const char* func_name) {
		Log::Error("%s failed while normalizing \"%s\": %s", func_name, std::string(str).c_str(), u_errorName(err));
		return std::string(str);
	};

	std::vector<UChar> uni(str.length() + 1); // including \0
	int32_t uni_length; // length in utf-16
	u_strFromUTF8Lenient(uni.data(), uni.size(), &uni_length, str.data(), str.length(), &err);
	if (U_FAILURE(err)) {
		return log_warning("u_strFromUTF8Lenient");
	}

	uni_length = u_strToLower(uni.data(), uni.size(), uni.data(), uni_length, "", &err);
	if (U_FAILURE(err)) {
		return log_warning("u_strToLower");
	}

	std::vector<char> res;
	int res_capac = uni.size() * 4 + 1; // a codepoint in utf-8 is at most 4 bytes
	res.resize(res_capac);

	const UNormalizer2* norm = unorm2_getNFKCInstance(&err);
	if (U_FAILURE(err)) {
		static bool err_reported = false;
		if (!err_reported) {
			Log::Error("Normalizer2::getNFKCInstance failed (%s). \"nrm\" is probably missing in the ICU data file. Unicode normalization will not work!", u_errorName(err));
			err_reported = true;
		}
		err = U_ZERO_ERROR;

		// error handling: return the lowercased string
		u_strToUTF8(res.data(), res_capac, &uni_length, uni.data(), uni_length, &err);
		if (U_FAILURE(err)) {
			return log_warning("u_strToUTF8 (1)");
		}

		return std::string(res.data(), uni_length);
	}

	std::vector<UChar> uni_norm(uni_length * 2 + 1); // * 2 for cases where the normalization is larger than the input
	auto uni_norm_length = unorm2_normalize(norm, uni.data(), uni_length, uni_norm.data(), uni_norm.size(), &err);

	if (U_FAILURE(err)) {
		log_warning("unorm2_normalize");

		err = U_ZERO_ERROR;

		// error handling: return the lowercased string
		u_strToUTF8(res.data(), res_capac, &uni_length, uni.data(), uni_length, &err);
		if (U_FAILURE(err)) {
			return log_warning("u_strToUTF8 (2)");
		}
	} else {
		// success: return the lowercased and normalized string
		u_strToUTF8(res.data(), res_capac, &uni_length, uni_norm.data(), uni_norm_length, &err);
		if (U_FAILURE(err)) {
			return log_warning("u_strToUTF8 (3)");
		}
	}

	return std::string(res.data(), uni_length);
#else
	auto result = std::string(str);
	std::transform(result.begin(), result.end(), result.begin(), tolower);
	return result;
#endif
}

} //namespace lcf
