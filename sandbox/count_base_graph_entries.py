from pathlib import Path


def main() -> None:
    graph_dir = Path(__file__).parent / "base_graphs"
    print("base_graph\trow\tnum_non_minus_one_sys_cols\tnum_non_minus_one_parity_cols")

    for family, representative, first_group_size in (
        ("NR_1_*", "NR_1_0.txt", 22),
        ("NR_2_*", "NR_2_0.txt", 10),
    ):
        graph_path = graph_dir / representative
        with graph_path.open() as graph_file:
            for row_number, line in enumerate(graph_file, start=1):
                values = line.split()
                first_group = values[:first_group_size]
                remaining_group = values[first_group_size:]
                first_count = sum(value != "-1" for value in first_group)
                remaining_count = sum(value != "-1" for value in remaining_group)
                print(
                    f"{family}\t{row_number - 1}\t"
                    f"{first_count}\t{remaining_count}"
                )


if __name__ == "__main__":
    main()
