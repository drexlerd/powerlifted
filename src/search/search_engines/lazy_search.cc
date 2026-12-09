#include "lazy_search.h"

#include "search.h"
#include "utils.h"

#include "../action.h"
#include "../task.h"

#include "../heuristics/heuristic.h"
#include "../open_lists/greedy_open_list.h"
#include "../states/sparse_states.h"

#include "../successor_generators/successor_generator.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <queue>
#include <vector>
#include <algorithm>
#include <random>
#include <chrono>

using namespace std;

// Time spent in the heuristic (Datalog evaluation and relaxed plan extraction), printed with the statistics.
static double heuristic_seconds = 0;

static int timed_heuristic(Heuristic &heuristic, const DBState &state, const Task &task) {
    const auto start = std::chrono::steady_clock::now();
    const int h = heuristic.compute_heuristic(state, task);
    heuristic_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return h;
}

template <class PackedStateT>
utils::ExitCode LazySearch<PackedStateT>::search(const Task &task,
                                                            SuccessorGenerator &generator,
                                                            Heuristic &heuristic)
{
    cout << "Starting greedy best first search" << endl;
    clock_t timer_start = clock();
    const auto action_schemas = task.get_action_schemas();
    StatePackerT packer(task);

    GreedyOpenList preferred_open_list;
    GreedyOpenList regular_open_list;

    const auto seed = uint64_t(0);
    auto rng = std::mt19937_64(seed);

    //cout << "@ Initial state: \n\t";
    //task.dump_state(task.initial_state);

    SearchNode& root_node = space.insert_or_get_previous_node(packer.pack(task.initial_state), LiftedOperatorId::no_operator, StateID::no_state);
    heuristic_layer = timed_heuristic(heuristic, task.initial_state, task);
    root_node.open(0, heuristic_layer);
    if (heuristic_layer == UNSOLVABLE_STATE) {
        cout << "Initial state is unsolvable!" << endl;
        exit(1);
    }
    statistics.inc_evaluations();
    cout << "Initial heuristic value " << heuristic_layer << endl;
    statistics.report_f_value_progress(heuristic_layer);
    regular_open_list.do_insertion(root_node.state_id, make_pair(heuristic_layer, 0));

    if (check_goal(task, generator, timer_start, task.initial_state, root_node, space)) return utils::ExitCode::SUCCESS;

    while ((not regular_open_list.empty()) or (not preferred_open_list.empty())) {
        StateID sid = get_top_node(preferred_open_list, regular_open_list); //regular_open_list.remove_min();
        SearchNode &node = space.get_node(sid);
        DBState state = packer.unpack(space.get_state(sid));
        if (node.status == SearchNode::Status::CLOSED) {
            continue;
        }
        node.close();
        int h = timed_heuristic(heuristic, state, task);
        statistics.inc_evaluations();
        statistics.inc_evaluated_states();
        if (h == UNSOLVABLE_STATE) {
            statistics.inc_dead_ends();
            statistics.inc_pruned_states();
            node.mark_as_unsolvable();
            continue;
        }
        int g = node.g;
        node.update_h(h);
        statistics.report_f_value_progress(h); // In GBFS f = h.
        statistics.inc_expanded();

        if (h < heuristic_layer) {
            heuristic_layer = h;
            boost_priority_preferred();
            cout << "New heuristic value expanded: h=" << h
                 << " [expansions: " << statistics.get_expanded()
                 << ", evaluations: " << statistics.get_evaluations()
                 << ", generations: " << statistics.get_generated()
                 << ", time: " << double(clock() - timer_start) / CLOCKS_PER_SEC << "]" << '\n';
        }
        assert(sid.id() >= 0 && (unsigned) sid.id() < space.size());

        if (check_goal(task, generator, timer_start, state, node, space)) return utils::ExitCode::SUCCESS;

        auto applicable = generator.get_applicable_actions(action_schemas, state);

        std::shuffle(applicable.begin(), applicable.end(), rng);

        statistics.inc_generated(applicable.size());

        for (const LiftedOperatorId& op_id:applicable) {
            const auto &action = action_schemas[op_id.get_index()];
            DBState s = generator.generate_successor(op_id, action, state);
            int dist = g + action.get_cost();
            auto &child_node =
                space.insert_or_get_previous_node(packer.pack(s), op_id, node.state_id);
            bool is_preferred = action_based_preferred
                ? std::binary_search(heuristic.get_preferred_actions().begin(), heuristic.get_preferred_actions().end(),
                                     std::make_pair(op_id.get_index(), op_id.get_instantiation()))
                : is_useful_operator(task, s, heuristic.get_useful_atoms());
            num_preferred_generated += is_preferred;
            if (child_node.status==SearchNode::Status::NEW) {
                // Inserted for the first time in the map
                child_node.open(dist, h);
                if (check_goal(task, generator, timer_start, state, node, space))
                    return utils::ExitCode::SUCCESS;

                if (all_operators_preferred or is_preferred) {
                    preferred_open_list.do_insertion(child_node.state_id, make_pair(h, dist));
                } else if (not is_preferred and not prune_relaxed_useless_operators) {
                    regular_open_list.do_insertion(child_node.state_id, make_pair(h, dist));
                }
            } else {
                if (dist < child_node.g) {
                    child_node.open(dist, h); // Reopening
                    statistics.inc_reopened();
                    if (all_operators_preferred or is_preferred) {
                        preferred_open_list.do_insertion(child_node.state_id, make_pair(h, dist));
                    } else if (not is_preferred and not prune_relaxed_useless_operators) {
                        regular_open_list.do_insertion(child_node.state_id, make_pair(h, dist));
                    }
                }
            }
        }
    }

    print_no_solution_found(timer_start);

    return utils::ExitCode::SEARCH_UNSOLVABLE;
}

template <class PackedStateT>
void LazySearch<PackedStateT>::print_statistics() const {
    statistics.print_detailed_statistics();
    space.print_statistics();
    std::cout << "Preferred successors: " << num_preferred_generated << std::endl;
    std::cout << "Heuristic time: " << heuristic_seconds << "s" << std::endl;
}


// explicit template instantiations
template class LazySearch<SparsePackedState>;