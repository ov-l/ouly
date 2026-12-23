// SPDX-License-Identifier: MIT

#include "ouly/serializers/detail/lite_yml_parser_context.hpp"
#include "ouly/utility/from_chars.hpp"
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ouly::detail
{

void parser_state::pop()
{
  if (context_ != nullptr)
  {
    while (context_->is_proxy_ && (context_->parent_ != nullptr))
    {
      context_ = context_->parent_;
    }
    auto* parent = context_->parent_;
    context_->post_init_object(this);
    context_ = parent;
  }
}

void parser_state::clear()
{
  while (context_ != nullptr)
  {
    pop();
  }
}

void parser_state::open_array()
{
  if (context_ == nullptr)
  {
    throw std::runtime_error("Unexpected array after the document value");
  }
  // An explicitly empty sequence is still a value, including when it is an array item.
  context_->has_value_ = true;
}

void parser_state::close_array()
{
  if (context_ != nullptr && !context_->has_value_)
  {
    pop();
  }
  pop();
}

void parser_state::open_array_item()
{
  while (context_ != nullptr && !context_->accepts_array_items() && context_->parent_ != nullptr)
  {
    pop();
  }
  if (context_ == nullptr)
  {
    throw std::runtime_error("Unexpected array item after the document value");
  }
  context_ = context_->add_item(this);
}

void parser_state::open_key(std::string_view ikey)
{
  if (context_ == nullptr)
  {
    throw std::runtime_error("Unexpected key after the document value");
  }
  context_ = context_->set_key(this, ikey);
}

void parser_state::assign_value(std::string_view slice)
{
  if (context_ == nullptr)
  {
    throw std::runtime_error("Unexpected scalar after the document value");
  }
  context_->has_value_ = true;
  context_->set_value(this, slice);
  pop();
}

auto find_field_name(std::string const* names, std::size_t count, std::string_view key) noexcept -> std::size_t
{
  for (std::size_t i = 0; i < count; ++i)
  {
    if (names[i] == key)
    {
      return i;
    }
  }
  return count;
}

auto is_null_scalar(std::string_view slice) noexcept -> bool
{
  return slice == "null";
}

void read_bool(bool& obj, std::string_view slice) noexcept
{
  obj = slice == "true" || slice == "True" || slice == "TRUE";
}

void read_integer(char& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(signed char& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(unsigned char& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(short& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(unsigned short& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(int& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(unsigned int& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(long& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(unsigned long& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(long long& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

void read_integer(unsigned long long& obj, std::string_view slice)
{
  ouly::from_chars(slice, obj);
}

} // namespace ouly::detail
