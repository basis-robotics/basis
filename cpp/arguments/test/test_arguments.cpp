#include <basis/arguments.h>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace basis::arguments {
namespace {

TEST(TestArguments, CommandLineToArgparseArgsVariants) {
  // Key-value pairs prepend program name and "--" prefix to keys.
  const std::vector<std::pair<std::string, std::string>> kv_pairs = {{"device", "/dev/video0"}, {"fps", "30"}};
  const auto from_kv = CommandLineToArgparseArgs("prog", kv_pairs);
  EXPECT_EQ(from_kv, (std::vector<std::string>{"prog", "--device", "/dev/video0", "--fps", "30"}));

  // Vector of strings prepends program name.
  const std::vector<std::string> raw_args = {"--flag", "true"};
  const auto from_vec = CommandLineToArgparseArgs("prog", raw_args);
  EXPECT_EQ(from_vec, (std::vector<std::string>{"prog", "--flag", "true"}));

  // argc/argv already includes program name and is passed through verbatim.
  const char *argv[] = {"real_prog", "--count", "7"};
  const auto from_argv = CommandLineToArgparseArgs("ignored", std::make_pair(3, argv));
  EXPECT_EQ(from_argv, (std::vector<std::string>{"real_prog", "--count", "7"}));
}

TEST(TestArguments, StringArgumentMetadataCreateValidAndUnknownTypes) {
  EXPECT_EQ(StringArgumentMetadata::Create("bad", "help", "nonexistent_type", false), nullptr);

  const std::array<std::string, 12> kExpectedTypes = {"bool",     "string",  "uint8_t",  "int8_t",
                                                      "uint16_t", "int16_t", "uint32_t", "int32_t",
                                                      "uint64_t", "int64_t", "float",    "double"};
  for (const auto &type_name : kExpectedTypes) {
    auto meta = StringArgumentMetadata::Create("arg", "help", type_name, true);
    ASSERT_NE(meta, nullptr) << "Failed for type: " << type_name;
    EXPECT_EQ(meta->type_metadata.type_name, type_name);
  }
}

TEST(TestArguments, StringArgumentParsingAndToJson) {
  std::vector<std::unique_ptr<ArgumentMetadataBase>> metadatas;
  metadatas.push_back(StringArgumentMetadata::Create("enabled", "bool arg", "bool", /*optional=*/false));
  metadatas.push_back(StringArgumentMetadata::Create("label", "string arg", "string", /*optional=*/false));
  // Arguments with default values must set optional=false so to_json reads via get<T>().
  metadatas.push_back(StringArgumentMetadata::Create("count", "int32 arg", "int32_t", /*optional=*/false, "42"));
  metadatas.push_back(StringArgumentMetadata::Create("scale", "double arg", "double", /*optional=*/false, "1.5"));
  metadatas.push_back(StringArgumentMetadata::Create("opt_missing", "omitted optional", "uint16_t", /*optional=*/true));
  metadatas.push_back(
      StringArgumentMetadata::Create("opt_present", "supplied optional", "uint16_t", /*optional=*/true));

  auto parser = ArgumentsBase::CreateArgumentParser(metadatas);
  ASSERT_NO_THROW(parser->parse_args({"prog", "--enabled", "TrUe", "--label", "camera", "--opt_present", "640"}));

  nlohmann::json result;
  for (const auto &meta : metadatas) {
    meta->type_metadata.to_json(*parser, meta->name, meta->optional, result[meta->name]);
  }

  EXPECT_EQ(result["enabled"], true);
  EXPECT_EQ(result["label"], "camera");
  EXPECT_EQ(result["count"], 42);
  EXPECT_DOUBLE_EQ(result["scale"].get<double>(), 1.5);
  EXPECT_TRUE(result["opt_missing"].is_null());
  EXPECT_EQ(result["opt_present"], 640);
}

TEST(TestArguments, BoolParsingAcceptsCaseInsensitiveAndBinaryValues) {
  const std::vector<std::pair<std::string, bool>> valid_cases = {
      {"true", true},   {"TRUE", true},   {"TrUe", true},   {"1", true},
      {"false", false}, {"FALSE", false}, {"FaLsE", false}, {"0", false},
  };

  for (const auto &[input, expected] : valid_cases) {
    std::vector<std::unique_ptr<ArgumentMetadataBase>> metadatas;
    metadatas.push_back(StringArgumentMetadata::Create("flag", "bool flag", "bool", false));
    auto parser = ArgumentsBase::CreateArgumentParser(metadatas);
    ASSERT_NO_THROW(parser->parse_args({"prog", "--flag", input})) << "Input: " << input;
    EXPECT_EQ(parser->get<bool>("--flag"), expected) << "Input: " << input;
  }

  for (const std::string invalid : {"yes", "no", "2", ""}) {
    std::vector<std::unique_ptr<ArgumentMetadataBase>> metadatas;
    metadatas.push_back(StringArgumentMetadata::Create("flag", "bool flag", "bool", false));
    auto parser = ArgumentsBase::CreateArgumentParser(metadatas);
    EXPECT_THROW(parser->parse_args({"prog", "--flag", invalid}), std::runtime_error) << "Input: " << invalid;
  }
}

struct SampleUnitArgs : public UnitArguments<SampleUnitArgs> {
  std::string device;
  int32_t fps = 0;
  std::optional<double> gain;

  inline static std::array<std::unique_ptr<ArgumentMetadataBase>, 3> argument_metadatas = {
      std::make_unique<TypedArgumentMetadata<std::string>>("device", "device path", /*optional=*/false),
      std::make_unique<TypedArgumentMetadata<int32_t>>("fps", "frame rate", /*optional=*/true, 30),
      std::make_unique<TypedArgumentMetadata<double>>("gain", "optional gain", /*optional=*/true),
  };

  void HandleParsedArgs(const argparse::ArgumentParser &parser) {
    device = parser.get<std::string>("--device");
    fps = parser.get<int32_t>("--fps");
    gain = parser.present<double>("--gain");
  }
};

TEST(TestArguments, UnitArgumentsParseSuccessAndDefaults) {
  auto parsed = SampleUnitArgs::ParseArgumentsVariant(
      std::vector<std::pair<std::string, std::string>>{{"device", "/dev/video0"}});
  ASSERT_TRUE(parsed.has_value()) << parsed.error();
  EXPECT_EQ(parsed->device, "/dev/video0");
  EXPECT_EQ(parsed->fps, 30);
  EXPECT_EQ(parsed->gain, std::nullopt);

  auto parsed_all = SampleUnitArgs::ParseArgumentsVariant(
      std::vector<std::string>{"--device", "/dev/video1", "--fps", "60", "--gain", "2.25"});
  ASSERT_TRUE(parsed_all.has_value()) << parsed_all.error();
  EXPECT_EQ(parsed_all->device, "/dev/video1");
  EXPECT_EQ(parsed_all->fps, 60);
  ASSERT_TRUE(parsed_all->gain.has_value());
  EXPECT_DOUBLE_EQ(*parsed_all->gain, 2.25);
}

TEST(TestArguments, UnitArgumentsReturnsErrorOnMissingOrInvalidArg) {
  // Missing required --device argument.
  auto missing = SampleUnitArgs::ParseArgumentsVariant(std::vector<std::string>{});
  EXPECT_FALSE(missing.has_value());

  // Non-numeric value for int32_t --fps argument.
  auto bad_int = SampleUnitArgs::ParseArgumentsVariant(
      std::vector<std::string>{"--device", "/dev/video0", "--fps", "not_a_number"});
  EXPECT_FALSE(bad_int.has_value());
}

} // namespace
} // namespace basis::arguments
