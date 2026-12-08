#ifndef SEARCH_LAZY_BEST_FIRST_SEARCH_H
#define SEARCH_LAZY_BEST_FIRST_SEARCH_H


#include "search.h"
#include "search_space.h"
#include "../open_lists/greedy_open_list.h"


template <class PackedStateT>
class LazySearch : public SearchBase {

    int priority_preferred;
    int priority_regular;

    // Weighted alternation (as in Tyr): pop weights[i] times from list i before switching. A boost on progress raises
    // the preferred list's weight, and every pop lowers it again (to at least 1), so the regular list still gets turns
    // after progress. Index 0 is the regular list, 1 the preferred list.
    bool alternate;
    int weights[2] = {1, 1};
    int current = 1;
    int num_current_pops = 0;

    void boost_priority_preferred(int inc = 1000) {
        priority_preferred += inc;
        weights[1] += inc;
    }

protected:
    SearchSpace<PackedStateT> space;

    int heuristic_layer{};
    bool all_operators_preferred;
    bool prune_relaxed_useless_operators;
    // Prefer a successor iff its ground action is in the relaxed plan (as Fast Downward does), instead of iff it
    // contains a useful atom. Needs a heuristic that fills get_preferred_actions().
    bool action_based_preferred;
    // Generated successors that are preferred, to check that the preferred actions match applicable ones.
    long num_preferred_generated = 0;
public:
    explicit LazySearch(bool dual_queue, bool prune, bool action_based_preferred = false, bool alternate = false) :
        alternate(alternate),
        all_operators_preferred(dual_queue),
        prune_relaxed_useless_operators(prune),
        action_based_preferred(action_based_preferred)
    {
        priority_preferred = 0;
        priority_regular = 0;
    }

    using StatePackerT = typename PackedStateT::StatePackerT;

    utils::ExitCode search(const Task &task, SuccessorGenerator &generator, Heuristic &heuristic) override;

    void print_statistics() const override;

    StateID get_top_node(GreedyOpenList &preferred, GreedyOpenList &other) {
        if (alternate) {
            GreedyOpenList *lists[2] = {&other, &preferred};
            if (lists[current]->empty() || num_current_pops >= weights[current]) {
                current = 1 - current;
                if (lists[current]->empty())
                    current = 1 - current;
                num_current_pops = 0;
            }
            ++num_current_pops;
            weights[1] = std::max(weights[1] - 1, 1);
            return lists[current]->remove_min();
        }
        if (priority_preferred >= priority_regular) {
            priority_preferred = std::max(priority_preferred-1, 0);
            if (not preferred.empty()) {
                return preferred.remove_min();
            }
            else {
                return other.remove_min();
            }
        } else {
            if (not other.empty()) {
                return other.remove_min();
            }
            else {
              return preferred.remove_min();
            }
        }
    }
};


#endif  // SEARCH_LAZY_BEST_FIRST_SEARCH_H
