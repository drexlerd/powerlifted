#! /usr/bin/env python

import platform
import re
import sys

from pathlib import Path

import pypddl_datasets

from downward.reports.absolute import AbsoluteReport
from lab.environments import ArrheniusEnvironment
from lab.experiment import Experiment
from lab.reports import Attribute, geometric_mean

DIR = Path(__file__).resolve().parent
REPO = DIR.parent.parent

sys.path.append(str(DIR.parent))

from search_parser import SearchParser



# Create custom report class with suitable info and error attributes.
class BaseReport(AbsoluteReport):
    INFO_ATTRIBUTES = ["wall_time_limit", "memory_limit"]
    ERROR_ATTRIBUTES = [
        "domain",
        "problem",
        "algorithm",
        "unexplained_errors",
        "error",
        "node",
    ]

import os
# ICAPS rerun on Arrhenius: suite and experiment directory from the environment (smoke test: htg-test).
SUITES = [os.environ.get("ICAPS27_SUITE", "htg")]
WALL_TIME_LIMIT = 10 * 60
ENV = ArrheniusEnvironment(
    setup=ArrheniusEnvironment.DEFAULT_SETUP,
    partition="fat",
    qos="normal",
    time_limit_per_task="24:00:00",
    memory_per_cpu="18048M",
    cpus_per_task=1,
    extra_options="#SBATCH --account=naiss2026-4-1391-cpu",
    # The steps rerun this script inside Slurm jobs, so they need the same settings.
    export=[*ArrheniusEnvironment.DEFAULT_EXPORT, *(f"{k}={os.environ[k]}" for k in ("ICAPS27_SUITE", "ICAPS27_EXP_DIR"))],
)
ENV.MAX_TASKS = 300

ATTRIBUTES = [
    "run_dir",
    "coverage",
    "unsolvable",
    "initial_h_value",
    "search_time_s",
    "total_time_s",
    "num_generated",
    "num_expanded",
    "search_time_ms_per_expanded",
    "cost",
    "length",
    "invalid",
    "memory_mb",
]

MEMORY_LIMIT = 16000

# Create a new experiment.
exp = Experiment(os.environ["ICAPS27_EXP_DIR"], environment=ENV)
exp.add_parser(SearchParser())

PLANNER_DIR = str(REPO / "powerlifted.py")

exp.add_resource("planner_exe", str(DIR / "gbfs-lazy-hff-poactionsalt-ff-noremove.sh"))

for SUITE in SUITES:
    for domain in pypddl_datasets.fetch_suite(SUITE).domains:
        for task in domain.tasks:
            run = exp.add_run()
            run.add_resource("domain", task.domain_path, symlink=True)
            run.add_resource("problem", task.task_path, symlink=True)
            run.add_command(
                "run_planner",
                ["{planner_exe}", PLANNER_DIR, "{domain}", "{problem}"],
                wall_time_limit=WALL_TIME_LIMIT,
                memory_limit=MEMORY_LIMIT,
            )
            run.set_property("domain", task.domain)
            run.set_property("problem", task.problem)
            run.set_property("algorithm", "powerlifted-gbfs-lazy-hff-poactionsalt-ff-noremove")
            run.set_property("wall_time_limit", WALL_TIME_LIMIT)
            run.set_property("memory_limit", MEMORY_LIMIT)
            run.set_property("id", ["powerlifted-gbfs-lazy-hff-poactionsalt-ff-noremove", task.domain, task.problem])

# Add step that writes experiment files to disk.
exp.add_step("build", exp.build)

# Add step that executes all runs.
exp.add_step("start", exp.start_runs)

exp.add_step("parse", exp.parse)

# Add step that collects properties from run directories and
# writes them to *-eval/properties.
exp.add_fetcher(name="fetch")

# Make a report.
exp.add_report(BaseReport(attributes=ATTRIBUTES), outfile="report.html")

# Parse the commandline and run the specified steps.
exp.run_steps()
