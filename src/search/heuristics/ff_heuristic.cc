#include "ff_heuristic.h"

#include "utils.h"

#include "../datalog/datalog.h"

#include "../datalog/annotations/annotation.h"


using namespace std;

class FFAnnotation : public datalog::Annotation {
    int rule_schema;
    size_t num_parameters;
    std::vector<GroundAction> &pi_ff;
    std::vector<GroundAction> &preferred_actions;

public:
    FFAnnotation(int rule_schema, size_t num_parameters, std::vector<GroundAction> &pi_ff,
                 std::vector<GroundAction> &preferred_actions)
        : rule_schema(rule_schema), num_parameters(num_parameters), pi_ff(pi_ff), preferred_actions(preferred_actions) {}

    void execute(int head,
                 const datalog::Datalog &datalog) override {
        std::vector<int> parameters = datalog.extract_variable_instantiation_from_rule(head);

        GroundAction a(make_pair(rule_schema, parameters));
        pi_ff.push_back(a);

        // The annotated rule is the action rule or, with action predicates removed, an effect rule merged with it, which
        // takes over the action rule's variable source table (action_predicate_removal.h). That table starts with the
        // action's parameters in order, and later transformations only update entries in place or append new ones, so
        // the first entries of the recovered instantiation are the ground action, also for split rules.
        assert(parameters.size() >= num_parameters);
        preferred_actions.emplace_back(rule_schema,
                                       std::vector<int>(parameters.begin(), parameters.begin() + num_parameters));
    }

    bool operator==(const Annotation &other) override {
        const FFAnnotation* other_ff = dynamic_cast<const FFAnnotation*>(&other);
        if (!other_ff) return false;
        return ((this->rule_schema != other_ff->rule_schema) and (&pi_ff == &other_ff->pi_ff));
    }
};



FFHeuristic::FFHeuristic(const Task &task, DatalogTransformationOptions opts) :
    datalog(initialize_datalog(task, get_annotation_generator(), opts)),
    // Cost-only queue order: the relaxed plan depends on achiever
    // tie-breaking, which the outside-cost order would change.
    grounder(datalog, datalog::H_ADD, false) {}

int FFHeuristic::compute_heuristic(const DBState &s, const Task &task) {
    pi_ff.clear();
    preferred_actions.clear();
    if (task.is_goal((s))) return 0;

    std::vector<datalog::Fact> state_facts = get_datalog_facts_from_state(s, task);

    int h_add = grounder.ground(datalog, state_facts, datalog.get_goal_atom_idx());

    //grounder.print_statistics(datalog);

    // Dominik (2026-2-8): Use unit cost rules
    //int ff_cost = 0;

    std::sort(pi_ff.begin(), pi_ff.end());
    pi_ff.erase(std::unique(pi_ff.begin(), pi_ff.end()), pi_ff.end());
    std::sort(preferred_actions.begin(), preferred_actions.end());
    preferred_actions.erase(std::unique(preferred_actions.begin(), preferred_actions.end()), preferred_actions.end());

    //for (const auto &action : pi_ff) {
    //    ff_cost += task.get_action_schema_by_index(action.first).get_cost();
    //}

    // ground() itself truncates the facts to the persistent base.
    for (const auto &r : datalog.get_rules())
        r->clean_up();
    if (h_add == std::numeric_limits<int>::max())
        return UNSOLVABLE_STATE;

    useful_atoms = datalog.get_useful_atoms();

    //return ff_cost;
    return pi_ff.size();
}

datalog::AnnotationGenerator FFHeuristic::get_annotation_generator() {
    datalog::AnnotationGenerator annotation_generator = [&](int action_schema_id, const Task &task) -> unique_ptr<datalog::Annotation> {
        // TODO Replace this check with enum
        if (action_schema_id < 0)
            return nullptr;
        return make_unique<FFAnnotation>(action_schema_id,
                                         task.get_action_schema_by_index(action_schema_id).get_parameters().size(),
                                         pi_ff, preferred_actions);
    };
    return annotation_generator;
}

