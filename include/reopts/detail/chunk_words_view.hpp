#pragma once
#include <array>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string_view>

namespace reopts::detail {

    /// A view over a `basic_string_view` that splits it into words based on
    /// snake_case, CamelCase, camelBack and digits. Assumes a valid C++
    /// identifier (ASCII letters/digits/`_`), so classification is ASCII-only
    /// and works for both `char` and `wchar_t` without locale or allocation.
    ///
    /// Splitting rules (maximal digit runs are their own words, lossless):
    /// - `_` is a delimiter (consecutive collapse, leading/trailing stripped).
    /// - letter <-> digit always splits: `foo2bar` -> `foo|2|bar`.
    /// - lower -> Upper splits: `fooBar` -> `foo|Bar`.
    /// - acronym boundary splits: `HTMLParser` -> `HTML|Parser`.
    template <typename Char>
    class BasicChunkWordsView : public std::ranges::view_interface<BasicChunkWordsView<Char>> {
      public:
        constexpr explicit BasicChunkWordsView(std::basic_string_view<Char> identifier) :
            identifier_(identifier) {}

        class iterator { // NOLINT(readability-identifier-naming)
          public:
            using iterator_concept  = std::forward_iterator_tag;
            using iterator_category = std::forward_iterator_tag;
            using value_type        = std::basic_string_view<Char>;
            using difference_type   = std::ptrdiff_t;
            using pointer           = std::basic_string_view<Char> const*;
            using reference         = std::basic_string_view<Char>;
            constexpr iterator()    = default;

            constexpr explicit iterator(std::basic_string_view<Char> strv) :
                iter_(strv.begin()), end_(strv.end()) {
                find_next();
            }

            static constexpr iterator sentinel(std::basic_string_view<Char> strv) {
                iterator res;
                res.iter_      = strv.end();
                res.end_       = strv.end();
                res.has_value_ = false;
                return res;
            }

            constexpr reference operator*() const { return current_word_; }

            constexpr iterator& operator++() {
                find_next();
                return *this;
            }

            constexpr iterator operator++(int) {
                auto tmp = *this;
                ++(*this);
                return tmp;
            }

            friend constexpr bool operator==(iterator const& lhs, iterator const& rhs) {
                return lhs.has_value_ == rhs.has_value_ &&
                       (lhs.has_value_ ? (lhs.iter_ == rhs.iter_) : true);
            }

          private:
            typename std::basic_string_view<Char>::iterator iter_       = {};
            typename std::basic_string_view<Char>::iterator end_        = {};
            typename std::basic_string_view<Char>::iterator word_start_ = {};
            std::basic_string_view<Char>                    current_word_ = {};
            bool                                            has_value_ = false;

            static constexpr bool is_lower(Char val) {
                return val >= static_cast<Char>('a') && val <= static_cast<Char>('z');
            }
            static constexpr bool is_upper(Char val) {
                return val >= static_cast<Char>('A') && val <= static_cast<Char>('Z');
            }
            static constexpr bool is_digit(Char val) {
                return val >= static_cast<Char>('0') && val <= static_cast<Char>('9');
            }
            static constexpr bool is_uscore(Char val) { return val == static_cast<Char>('_'); }

            constexpr void find_next() {
                // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
                while (iter_ != end_ && is_uscore(*iter_)) {
                    ++iter_;
                }
                if (iter_ == end_) {
                    has_value_ = false;
                    return;
                }

                word_start_ = iter_;
                for (; iter_ != end_; ++iter_) {
                    Char val = *iter_;

                    if (is_uscore(val)) {
                        current_word_ = std::basic_string_view<Char>(word_start_, iter_);
                        while (iter_ != end_ && is_uscore(*iter_)) {
                            ++iter_;
                        }
                        has_value_ = true;
                        return;
                    }

                    if (iter_ != word_start_) {
                        Char prev       = *(iter_ - 1);
                        bool cur_upper  = is_upper(val);
                        bool cur_digit  = is_digit(val);
                        bool prev_lower = is_lower(prev);
                        bool prev_upper = is_upper(prev);
                        bool prev_digit = is_digit(prev);
                        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
                        bool next_lower = ((iter_ + 1) != end_) && is_lower(*(iter_ + 1));

                        bool is_digit_boundary   = prev_digit != cur_digit;
                        bool is_lower_to_upper   = cur_upper && prev_lower;
                        bool is_acronym_boundary = cur_upper && prev_upper && next_lower;

                        if (is_digit_boundary || is_lower_to_upper || is_acronym_boundary) {
                            current_word_ = std::basic_string_view<Char>(word_start_, iter_);
                            has_value_    = true;
                            return;
                        }
                    }
                }
                // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)

                if (word_start_ != end_) {
                    current_word_ = std::basic_string_view<Char>(word_start_, end_);
                    has_value_    = true;
                    iter_         = end_;
                } else {
                    has_value_ = false;
                }
            }
        };

        [[nodiscard]]
        constexpr iterator begin() const {
            return iterator(identifier_);
        }

        [[nodiscard]]
        constexpr iterator end() const {
            return iterator::sentinel(identifier_);
        }

      private:
        std::basic_string_view<Char> identifier_;
    };

    using ChunkWordsView  = BasicChunkWordsView<char>;
    using WChunkWordsView = BasicChunkWordsView<wchar_t>;

    /// Range adaptor (`std::views` idiom): `chunk_words(id)` and `id | chunk_words`,
    /// generic over `char`/`wchar_t`.
    struct chunk_words_fn : std::ranges::range_adaptor_closure<chunk_words_fn> {
        template <typename Char>
        [[nodiscard]]
        constexpr BasicChunkWordsView<Char> operator()(std::basic_string_view<Char> id) const {
            return BasicChunkWordsView<Char>{id};
        }

        template <typename Char>
        [[nodiscard]]
        constexpr BasicChunkWordsView<Char> operator()(Char const* id) const {
            return BasicChunkWordsView<Char>{std::basic_string_view<Char>{id}};
        }
    };

    constexpr inline chunk_words_fn chunk_words{};

    static_assert(std::ranges::view<ChunkWordsView>);
    static_assert(std::forward_iterator<ChunkWordsView::iterator>);
    static_assert(std::same_as<decltype(chunk_words(std::string_view{})), ChunkWordsView>);
    static_assert(std::same_as<decltype(chunk_words(std::wstring_view{})), WChunkWordsView>);

    static_assert([] {
        auto check = [](auto id, auto expected) constexpr {
            auto view = chunk_words(id);
            auto it   = view.begin();
            for (auto exp : expected) {
                if (it == view.end() || *it != exp) {
                    return false;
                }
                ++it;
            }
            return it == view.end();
        };
        return check("fooBar", std::array<std::string_view, 2>{"foo", "Bar"}) &&
               check("HTMLParser", std::array<std::string_view, 2>{"HTML", "Parser"}) &&
               check("foo2bar", std::array<std::string_view, 3>{"foo", "2", "bar"}) &&
               check("UTF8Parser", std::array<std::string_view, 3>{"UTF", "8", "Parser"}) &&
               check("_foo__bar_", std::array<std::string_view, 2>{"foo", "bar"}) &&
               check("", std::array<std::string_view, 0>{}) && check("___", std::array<std::string_view, 0>{});
    }());
    static_assert([] {
        auto view = chunk_words(std::wstring_view{L"foo2Bar"});
        auto it   = view.begin();
        return *it++ == L"foo" && *it++ == L"2" && *it++ == L"Bar" && it == view.end();
    }());
} // namespace reopts::detail
