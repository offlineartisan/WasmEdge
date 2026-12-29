// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright The WasmEdge Authors

#include "common/utf8.h"

#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace std::literals;
using WasmEdge::isValidUTF8;
using WasmEdge::utf8SequenceLength;

TEST(UTF8Test, IsValidUTF8) {
  // Test isValidUTF8 and utf8SequenceLength.
  //
  //   1.  ASCII.
  //   2.  Sequence lengths.
  //   3.  The highest scalar value.
  //   4.  Overlong forms.
  //   5.  Surrogates.
  //   6.  Truncated sequences.
  //   7.  Bad bytes.

  // ASCII.
  EXPECT_TRUE(isValidUTF8(""sv));
  EXPECT_TRUE(isValidUTF8("abc"sv));
  EXPECT_TRUE(isValidUTF8("\x00\x7F"sv));
  EXPECT_EQ(utf8SequenceLength("a"sv, 0), 1U);

  // Sequence lengths.
  EXPECT_EQ(utf8SequenceLength("\xC2\x80"sv, 0), 2U);
  EXPECT_EQ(utf8SequenceLength("\xE2\x82\xAC"sv, 0), 3U);
  EXPECT_EQ(utf8SequenceLength("\xF0\x9F\x98\x80"sv, 0), 4U);
  EXPECT_TRUE(isValidUTF8("\xC2\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"sv));

  // The highest scalar value.
  EXPECT_TRUE(isValidUTF8("\xF4\x8F\xBF\xBF"sv));
  EXPECT_FALSE(isValidUTF8("\xF4\x90\x80\x80"sv));
  EXPECT_FALSE(isValidUTF8("\xF5\x80\x80\x80"sv));

  // Overlong forms.
  EXPECT_FALSE(isValidUTF8("\xC0\x80"sv));
  EXPECT_FALSE(isValidUTF8("\xC1\xBF"sv));
  EXPECT_FALSE(isValidUTF8("\xE0\x9F\xBF"sv));
  EXPECT_FALSE(isValidUTF8("\xF0\x8F\xBF\xBF"sv));

  // Surrogates.
  EXPECT_TRUE(isValidUTF8("\xED\x9F\xBF"sv));
  EXPECT_FALSE(isValidUTF8("\xED\xA0\x80"sv));
  EXPECT_FALSE(isValidUTF8("\xED\xBF\xBF"sv));
  EXPECT_TRUE(isValidUTF8("\xEE\x80\x80"sv));

  // Truncated sequences.
  EXPECT_FALSE(isValidUTF8("\xC2"sv));
  EXPECT_FALSE(isValidUTF8("\xE2\x82"sv));
  EXPECT_FALSE(isValidUTF8("\xF0\x9F\x98"sv));
  EXPECT_FALSE(isValidUTF8("a\xF0"sv));

  // Bad bytes.
  EXPECT_FALSE(isValidUTF8("\x80"sv));
  EXPECT_FALSE(isValidUTF8("\xBF"sv));
  EXPECT_FALSE(isValidUTF8("\xC2\x41"sv));
  EXPECT_FALSE(isValidUTF8("\xF8\x88\x80\x80\x80"sv));
  EXPECT_FALSE(isValidUTF8("\xFF"sv));
}

TEST(UTF8Test, AsciiFastPathBoundaries) {
  // Pure ASCII across lengths 0..128 and unaligned offsets 0..31 to cover
  // scalar, 8B SWAR, 16B SSE2/SWAR, and 32B SSE2 loops plus tails.
  std::string AsciiBuf(192, 'a');
  for (size_t Off = 0; Off < 32; ++Off) {
    for (size_t Len = 0; Len <= 128; ++Len) {
      EXPECT_TRUE(isValidUTF8(std::string_view(AsciiBuf.data() + Off, Len)));
    }
  }

  // Valid multi-byte sequences embedded at every offset 0..66 inside ASCII.
  const std::vector<std::string_view> ValidSeqs = {
      "\xC2\x80"sv,     "\xDF\xBF"sv,         "\xE0\xA0\x80"sv,
      "\xE2\x82\xAC"sv, "\xF0\x9F\x98\x80"sv, "\xF4\x8F\xBF\xBF"sv,
  };
  for (std::string_view Seq : ValidSeqs) {
    for (size_t Off = 0; Off <= 66; ++Off) {
      std::string S(Off, 'x');
      S.append(Seq);
      EXPECT_TRUE(isValidUTF8(S));
      S.append(40, 'y');
      EXPECT_TRUE(isValidUTF8(S));
    }
  }

  // Invalid byte sequences embedded at every offset 0..66 inside ASCII.
  const std::vector<std::string_view> InvalidSeqs = {
      "\x80"sv,
      "\xBF"sv,
      "\xC0\x80"sv,
      "\xC1\xBF"sv,
      "\xC2\x41"sv,
      "\xE0\x9F\xBF"sv,
      "\xED\xA0\x80"sv,
      "\xED\xBF\xBF"sv,
      "\xF0\x8F\xBF\xBF"sv,
      "\xF4\x90\x80\x80"sv,
      "\xFF"sv,
  };
  for (std::string_view Seq : InvalidSeqs) {
    for (size_t Off = 0; Off <= 66; ++Off) {
      std::string S(Off, 'a');
      S.append(Seq);
      EXPECT_FALSE(isValidUTF8(S));
      S.append(40, 'b');
      EXPECT_FALSE(isValidUTF8(S));
    }
  }

  // Truncated multi-byte sequences at every tail offset 0..66.
  const std::vector<std::string_view> TruncSeqs = {
      "\xC2"sv,
      "\xE2\x82"sv,
      "\xF0\x9F\x98"sv,
  };
  for (std::string_view Seq : TruncSeqs) {
    for (size_t Off = 0; Off <= 66; ++Off) {
      std::string S(Off, 'm');
      S.append(Seq);
      EXPECT_FALSE(isValidUTF8(S));
    }
  }

  // Pure non-ASCII and alternating ASCII/non-ASCII inputs.
  std::string NonAscii;
  std::string Alternating;
  for (int I = 0; I < 64; ++I) {
    NonAscii.append("\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80"sv);
    Alternating.push_back('z');
    Alternating.append("\xC3\xA9"sv);
  }
  EXPECT_TRUE(isValidUTF8(NonAscii));
  EXPECT_TRUE(isValidUTF8(Alternating));
  NonAscii[99] = '\x80';
  EXPECT_FALSE(isValidUTF8(NonAscii));
}

} // namespace
