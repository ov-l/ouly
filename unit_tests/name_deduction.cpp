#include "catch2/catch_all.hpp"
#include "ouly/reflection/detail/base_concepts.hpp"
#include "ouly/reflection/visitor.hpp"
#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

TEST_CASE("Member name inside function")
{
  using namespace std::string_view_literals;
  struct TestStruct
  {
    int variable;
  };

  auto fn = []<typename T>(T&& xobj) constexpr noexcept -> decltype(auto)
  {
    auto&& [obj] = std::forward<T>(xobj);
    return ouly::detail::field_ref{std::forward<decltype(obj)>(obj)};
  };
  auto constexpr fref = fn(ouly::detail::xobj<TestStruct>);
  REQUIRE((std::string_view)ouly::detail::deduce_field_name<TestStruct, fref>() == "variable"sv);
}

struct TestStruct
{
  int variable;
};

TEST_CASE("Member name outside function")
{
  using namespace std::string_view_literals;

  auto fn = []<typename T>(T&& xobj) constexpr noexcept -> decltype(auto)
  {
    auto&& [obj] = std::forward<T>(xobj);
    return ouly::detail::field_ref{std::forward<decltype(obj)>(obj)};
  };
  auto constexpr fref = fn(ouly::detail::xobj<TestStruct>);
  REQUIRE((std::string_view)ouly::detail::deduce_field_name<TestStruct, fref>() == "variable"sv);
}

TEST_CASE("Nested member name inside function")
{
  using namespace std::string_view_literals;
  struct NestedTestStruct
  {
    struct Internal
    {
      int variable;
    };
  };

  auto fn = []<typename T>(T&& xobj) constexpr noexcept -> decltype(auto)
  {
    auto&& [obj] = std::forward<T>(xobj);
    return ouly::detail::field_ref{std::forward<decltype(obj)>(obj)};
  };
  auto constexpr fref = fn(ouly::detail::xobj<NestedTestStruct::Internal>);
  REQUIRE((std::string_view)ouly::detail::deduce_field_name<NestedTestStruct::Internal, fref>() == "variable"sv);
}

struct NestedTestStruct
{
  struct Internal
  {
    int variable;
  };
};

TEST_CASE("Nested member name outside function")
{
  using namespace std::string_view_literals;

  auto fn = []<typename T>(T&& xobj) constexpr noexcept -> decltype(auto)
  {
    auto&& [obj] = std::forward<T>(xobj);
    return ouly::detail::field_ref{std::forward<decltype(obj)>(obj)};
  };
  auto constexpr fref = fn(ouly::detail::xobj<NestedTestStruct::Internal>);
  REQUIRE((std::string_view)ouly::detail::deduce_field_name<NestedTestStruct::Internal, fref>() == "variable"sv);
}

struct EmptyStruct
{};

struct MultiFieldStruct
{
  int         first;
  std::string second;
  int         third;
};

struct StdArrayStruct
{
  std::array<int, 3> values;
  int                last;
};

struct RawArrayStruct
{
  int values[3];
  int last;
};

struct WideStruct
{
  int f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19, f20, f21, f22, f23, f24,
   f25, f26, f27, f28, f29, f30, f31, f32, f33, f34, f35, f36, f37, f38, f39, f40, f41, f42, f43, f44, f45, f46, f47,
   f48, f49, f50, f51, f52, f53, f54, f55, f56, f57, f58, f59, f60, f61, f62, f63;
};

TEST_CASE("Aggregate field count")
{
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<EmptyStruct> == 0);
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<TestStruct> == 1);
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<MultiFieldStruct> == 3);
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<StdArrayStruct> == 2);
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<std::array<int, 3>> == 3);
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<WideStruct> == ouly::detail::max_aggregate_fields);
  // Brace elision counts every element of a raw array, so aggregate_lookup rejects such a struct
  STATIC_REQUIRE(ouly::detail::aggregate_field_count<RawArrayStruct> == 4);
}

TEST_CASE("Field names")
{
  using namespace std::string_view_literals;

  static constexpr auto names = ouly::detail::get_field_names<MultiFieldStruct>();
  STATIC_REQUIRE(std::tuple_size_v<std::remove_cvref_t<decltype(names)>> == 3);
  STATIC_REQUIRE(std::get<0>(names) == "first"sv);
  STATIC_REQUIRE(std::get<1>(names) == "second"sv);
  STATIC_REQUIRE(std::get<2>(names) == "third"sv);

  static constexpr auto wide_names = ouly::detail::get_field_names<WideStruct>();
  STATIC_REQUIRE(std::get<0>(wide_names) == "f0"sv);
  STATIC_REQUIRE(std::get<63>(wide_names) == "f63"sv);
}

TEST_CASE("Cached field names")
{
  struct LocalStruct
  {
    int         local_first;
    std::string local_second;
  };

  auto const& names = ouly::detail::get_cached_field_names<MultiFieldStruct, ouly::pass_through_transform>();
  STATIC_REQUIRE(std::tuple_size_v<std::remove_cvref_t<decltype(names)>> == 3);
  REQUIRE(std::get<0>(names) == "first");
  REQUIRE(std::get<1>(names) == "second");
  REQUIRE(std::get<2>(names) == "third");

  auto const& local_names = ouly::detail::get_cached_field_names<LocalStruct, ouly::pass_through_transform>();
  STATIC_REQUIRE(std::tuple_size_v<std::remove_cvref_t<decltype(local_names)>> == 2);
  REQUIRE(std::get<0>(local_names) == "local_first");
  REQUIRE(std::get<1>(local_names) == "local_second");

  auto const& nested_names =
   ouly::detail::get_cached_field_names<NestedTestStruct::Internal, ouly::pass_through_transform>();
  REQUIRE(std::get<0>(nested_names) == "variable");

  auto const& empty_names = ouly::detail::get_cached_field_names<EmptyStruct, ouly::pass_through_transform>();
  REQUIRE(empty_names.empty());
}

TEST_CASE("Field references")
{
  using ouly::detail::get_field_ref;

  MultiFieldStruct object{1, "two", 3};
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<0>(object)), int&>);
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<1>(object)), std::string&>);
  STATIC_REQUIRE(std::is_same_v<ouly::detail::field_type<1, MultiFieldStruct>, std::string>);

  REQUIRE(&get_field_ref<0>(object) == &object.first);
  REQUIRE(&get_field_ref<1>(object) == &object.second);
  REQUIRE(&get_field_ref<2>(object) == &object.third);

  get_field_ref<1>(object) = "changed";
  get_field_ref<2>(object) = 30;
  REQUIRE(object.first == 1);
  REQUIRE(object.second == "changed");
  REQUIRE(object.third == 30);

  auto const& const_object = object;
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<0>(const_object)), int const&>);
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<1>(const_object)), std::string const&>);
  REQUIRE(&get_field_ref<2>(const_object) == &object.third);

  std::array<int, 3> values{1, 2, 3};
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<1>(values)), int&>);
  STATIC_REQUIRE(std::is_same_v<decltype(get_field_ref<1>(std::as_const(values))), int const&>);
  get_field_ref<1>(values) = 20;
  REQUIRE(values == std::array<int, 3>{1, 20, 3});

  WideStruct wide{};
  get_field_ref<63>(wide) = 63;
  REQUIRE(wide.f63 == 63);
  REQUIRE(wide.f62 == 0);
}
