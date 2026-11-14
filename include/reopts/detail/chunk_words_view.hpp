#pragma once
#include <ranges>
#include <string_view>

namespace reopts::detail {

    /// A view over a string_view that splits it into words based on snake_case, CamelCase,
    /// camelBack and digits. It assumes the string_view is a valid C++ identifier, thus no spaces
    /// or high Unicode code points are expected.
    ///
    /// Splitting rules (maximal digit runs are their own words, so the split is lossless):
    /// - `_` is a delimiter (consecutive underscores collapse, leading/trailing are stripped).
    /// - letter <-> digit always splits: `foo2bar` -> `foo|2|bar`, `UTF8` -> `UTF|8`.
    /// - lower -> Upper splits: `fooBar` -> `foo|Bar`.
    /// - acronym boundary splits: `HTMLParser` -> `HTML|Parser`.
    class ChunkWordsView : public std::ranges::view_interface<ChunkWordsView> {
      public:
        constexpr explicit ChunkWordsView(std::string_view identifier) : identifier_(identifier) {}

        class iterator { // NOLINT(readability-identifier-naming): the name "iterator" is
                         // conventional for iterators.
          public:
            using iterator_concept  = std::forward_iterator_tag;
            using iterator_category = std::forward_iterator_tag;
            using value_type        = std::string_view;
            using difference_type   = std::ptrdiff_t;
            using pointer           = std::string_view const*;
            using reference         = std::string_view;
            constexpr iterator()    = default;

            constexpr explicit iterator(std::string_view strv) :
                iter_(strv.begin()), end_(strv.end()) {
                find_next();
            }

            // Sentinel constructor for end()
            static constexpr iterator sentinel(std::string_view strv) {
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
            std::string_view::iterator iter_       = {};
            std::string_view::iterator end_        = {};
            std::string_view::iterator word_start_ = {};
            std::string_view           current_word_;
            bool                       has_value_ = false;

            static constexpr bool is_lower(char val) { return val >= 'a' && val <= 'z'; }

            static constexpr bool is_upper(char val) { return val >= 'A' && val <= 'Z'; }

            static constexpr bool is_digit(char val) { return val >= '0' && val <= '9'; }

            constexpr void find_next() {
                // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic): We need to rely on
                // iterator increment and decrement to traverse the string_view. Skip leading
                // underscores
                while (iter_ != end_ && *iter_ == '_') {
                    ++iter_;
                }
                if (iter_ == end_) {
                    has_value_ = false;
                    return;
                }

                word_start_ = iter_;
                for (; iter_ != end_; ++iter_) {
                    char val = *iter_;

                    // Handle snake_case delimiter
                    if (val == '_') {
                        current_word_ = std::string_view(word_start_, iter_);
                        // Skip consecutive underscores
                        while (iter_ != end_ && *iter_ == '_') {
                            ++iter_;
                        }
                        has_value_ = true;
                        return;
                    }

                    // Handle CamelCase / camelBack / digit word boundaries
                    if (iter_ != word_start_) {
                        char prev       = *(iter_ - 1);
                        bool cur_upper  = is_upper(val);
                        bool cur_digit  = is_digit(val);
                        bool prev_lower = is_lower(prev);
                        bool prev_upper = is_upper(prev);
                        bool prev_digit = is_digit(prev);
                        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic):
                        // lookahead for acronym boundary (e.g. HTMLParser).
                        bool next_lower = ((iter_ + 1) != end_) && is_lower(*(iter_ + 1));

                        // Any letter <-> digit transition splits, keeping maximal digit runs
                        // together: foo2bar -> foo|2|bar, UTF8 -> UTF|8, 2Number -> 2|Number.
                        bool is_digit_boundary   = prev_digit != cur_digit;
                        bool is_lower_to_upper   = cur_upper && prev_lower;
                        bool is_acronym_boundary = cur_upper && prev_upper && next_lower;

                        if (is_digit_boundary || is_lower_to_upper || is_acronym_boundary) {
                            current_word_ = std::string_view(word_start_, iter_);
                            has_value_    = true;
                            return;
                        }
                    }
                    // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
                }

                // Final word trailing edge
                if (word_start_ != end_) {
                    current_word_ = std::string_view(word_start_, end_);
                    has_value_    = true;
                    iter_         = end_; // Terminate on next increment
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
        std::string_view identifier_;
    };

    /// Range adaptor following the `std::ranges` idiom (`std::views::split`, ...):
    /// - direct: `chunk_words(id)`
    /// - piped:  `id | chunk_words`
    struct chunk_words_fn : std::ranges::range_adaptor_closure<chunk_words_fn> {
        [[nodiscard]]
        constexpr ChunkWordsView operator()(std::string_view identifier) const {
            return ChunkWordsView{identifier};
        }
    };

    constexpr inline chunk_words_fn chunk_words{};

    static_assert(std::ranges::view<ChunkWordsView>);
    static_assert(std::forward_iterator<ChunkWordsView::iterator>);
    static_assert(std::same_as<decltype(chunk_words(std::string_view{})), ChunkWordsView>);

    // Compile-time smoke test: also proves find_next() is truly constexpr
    // (std::isupper/std::islower would have blocked this).
    static_assert([] {
        auto check = [](std::string_view identifier, auto expected) constexpr {
            ChunkWordsView view(identifier);
            auto           iter = view.begin();
            for (auto exp : expected) {
                if (iter == view.end() || *iter != exp) {
                    return false;
                }
                ++iter;
            }
            return iter == view.end();
        };
        return check("fooBar", std::array<std::string_view, 2>{"foo", "Bar"}) &&
               check("HTMLParser", std::array<std::string_view, 2>{"HTML", "Parser"}) &&
               check("foo2bar", std::array<std::string_view, 3>{"foo", "2", "bar"}) &&
               check("UTF8Parser", std::array<std::string_view, 3>{"UTF", "8", "Parser"}) &&
               check("_foo__bar_", std::array<std::string_view, 2>{"foo", "bar"}) &&
               check("", std::array<std::string_view, 0>{}) &&
               check("___", std::array<std::string_view, 0>{});
    }());
} // namespace reopts::detail
