#ifndef SEARCH_DATALOG_TRANSFORMATIONS_REMOVE_EQUIVALENT_RULES_H_
#define SEARCH_DATALOG_TRANSFORMATIONS_REMOVE_EQUIVALENT_RULES_H_

#include "../datalog.h"

#include "../rules/rule_base.h"
#include "../rules/generic_rule.h"
#include "../rules/join.h"
#include "../rules/product.h"
#include "../rules/project.h"

#include <algorithm>
#include <set>
#include <unordered_map>

namespace datalog {

bool Datalog::remove_duplicate_rules() {
    // Merging predicate q into predicate p (because one rule of each is
    // equivalent) is only sound if that rule is the *only* rule defining each
    // of them; otherwise their extensions can differ and rewriting q-atoms
    // into p-atoms changes the program. All auxiliary predicates the current
    // transformations introduce have a single defining rule, but the check is
    // explicit so a future transformation with multi-rule auxiliary
    // predicates cannot silently miscompile.
    std::unordered_map<int, int> num_defining_rules;
    for (const auto &rule : rules) {
        if (rule->get_effect().is_pred_symbol_new())
            ++num_defining_rules[rule->get_effect().get_predicate_index()];
    }

    std::vector<size_t> to_be_deleted;
    std::vector<bool> will_be_deleted(rules.size(), false);
    for (size_t i = 0; i < rules.size(); i++) {
        std::set<size_t> equivalent_to_i;
        // The rule that defines each predicate merged into predicate_i, to remap variable source entries below.
        std::unordered_map<int, size_t> rule_of_predicate;
        // We only consider rules that have newly introduced predicate symbols as candidates for deletion
        if (!rules[i]->get_effect().is_pred_symbol_new() or will_be_deleted[i])
            continue;

        int predicate_i = rules[i]->get_effect().get_predicate_index();
        for (size_t j = i + 1; j < rules.size(); j++) {
            if (!rules[j]->get_effect().is_pred_symbol_new() or will_be_deleted[j])
                continue;
            if (!rules[i]->is_equivalent(*rules[j]))
                continue;
            int predicate_j = rules[j]->get_effect().get_predicate_index();
            if (predicate_j == predicate_i) {
                // A literal duplicate of rule i is safe to drop without any
                // predicate replacement.
                to_be_deleted.emplace_back(j);
                will_be_deleted[j] = true;
            }
            else if (num_defining_rules[predicate_i] == 1 &&
                     num_defining_rules[predicate_j] == 1) {
                equivalent_to_i.insert(predicate_j);
                rule_of_predicate[predicate_j] = j;
                to_be_deleted.emplace_back(j);
                will_be_deleted[j] = true;
            }
        }
        DatalogAtom head_rule_i = rules[i]->get_effect();
        for (size_t j = 0; j < rules.size(); j++) {
            size_t counter = 0;
            for (const DatalogAtom &condition : rules[j]->get_conditions()) {
                const int old_predicate = condition.get_predicate_index();  // condition is replaced below
                if (equivalent_to_i.count(old_predicate) > 0) {
                    /*
                     * Whenever equivalent atoms are replaced in rule bodies, we need to use the
                     * old variable names.
                     */
                    std::vector<Term> old_args;
                    for (auto t : rules[j]->get_condition_arguments(counter)) {
                        old_args.emplace_back(t);
                    }
                    DatalogAtom new_atom = head_rule_i;
                    new_atom.update_arguments(old_args);
                    rules[j]->replace_single_condition(counter, new_atom);

                    /*
                     * Indirect entries of rule j that point to this condition give the position of the variable in
                     * the variable source table of the condition's achiever rule. The achiever is now rule i, whose
                     * table may list the variables in another order than the table of the removed rule, so map
                     * each such entry to the entry of rule i with the same source: the two rules have the same
                     * conditions, so an entry's (condition, position) pair identifies the variable in both.
                     */
                    const auto &removed_table =
                        rules[rule_of_predicate.at(old_predicate)]->get_variable_source_object_by_ref().get_table();
                    const auto &kept_table = rules[i]->get_variable_source_object_by_ref().get_table();
                    VariableSource source = rules[j]->get_variable_source_object();
                    for (std::pair<int, int> &entry : source.get_table()) {
                        if (entry.first != int(counter))
                            continue;
                        auto it = std::find(kept_table.begin(), kept_table.end(), removed_table[entry.second]);
                        assert(it != kept_table.end());
                        entry.second = int(it - kept_table.begin());
                    }
                    rules[j]->update_variable_source_table(std::move(source));
                }
                ++counter;
            }
        }
    }

    // TODO Do in a smarter way, obviously.
    std::sort(to_be_deleted.begin(), to_be_deleted.end());
    std::reverse(to_be_deleted.begin(), to_be_deleted.end());
    for (size_t &i : to_be_deleted) {
        rules.erase(rules.begin() + i);
    }

    std::cout << "Iteration removed " << to_be_deleted.size() << " equivalent rules." << std::endl;
    return (to_be_deleted.size() > 0);

}

}


#endif //SEARCH_DATALOG_TRANSFORMATIONS_REMOVE_EQUIVALENT_RULES_H_
