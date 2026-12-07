/*
 * Copyright 2026 Fenris Creations
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "Modes.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
void PrintUsage()
{
    std::printf(
        "usage:\n"
        "  cluster_tests test [name filter]\n"
        "      runs the assertion suite, or the tests whose name contains the filter; exits nonzero on failure\n"
        "  cluster_tests bench [--frames N] [--warmup N] [--seed N]\n"
        "      prints mean and p99 microseconds per Update for 64 to 1024 inputs\n"
        "  cluster_tests scenario <name> [--csv file] [--trace file] [--seed N] [--frames N] [--join-angle D]\n"
        "                         [--smoothing MS]\n"
        "                         [--shuffle] [--quiet]\n"
        "      prints per-frame metrics of one scenario; --trace writes every frame as JSON for viewer.html\n"
        "  cluster_tests shake [--smoothing MS] [--max-distance D]\n"
        "      prints how far clusters move beyond their own inputs in every scenario, without and with smoothing\n"
        "  cluster_tests list\n"
        "      prints the scenario names, default seeds and descriptions\n");
}
}

bool ParseNumber(const std::string& in_text, uint32_t& out_value)
{
    if (in_text.empty() || in_text[0] < '0' || in_text[0] > '9')
    {
        return false;
    }
    errno = 0;
    char* pEnd = nullptr;
    const unsigned long long value = std::strtoull(in_text.c_str(), &pEnd, 10);
    if (errno != 0 || pEnd == nullptr || *pEnd != '\0' || value > 0xFFFFFFFFull)
    {
        return false;
    }
    out_value = static_cast<uint32_t>(value);
    return true;
}

int main(int in_argc, char** in_argv)
{
    if (in_argc < 2)
    {
        PrintUsage();
        return 2;
    }
    const std::string mode = in_argv[1];
    std::vector<std::string> args;
    for (int index = 2; index < in_argc; ++index)
    {
        args.emplace_back(in_argv[index]);
    }
    if (mode == "test")
    {
        return RunTests(args);
    }
    if (mode == "bench")
    {
        return RunBench(args);
    }
    if (mode == "scenario")
    {
        return RunScenarioMode(args);
    }
    if (mode == "shake")
    {
        return RunShakeMode(args);
    }
    if (mode == "list")
    {
        return RunListMode();
    }
    PrintUsage();
    return 2;
}
