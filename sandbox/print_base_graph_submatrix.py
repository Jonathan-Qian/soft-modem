from pathlib import Path


def main() -> None:
    graph_dir = Path(__file__).parent / "base_graphs"

    for graph_path in sorted(graph_dir.glob("*.txt")):
        if graph_path.name.startswith("NR_1_"):
            first_column = 22
        elif graph_path.name.startswith("NR_2_"):
            first_column = 10
        else:
            raise ValueError(f"Unrecognized base graph file: {graph_path.name}")

        rows = [
            [int(value) for value in line.split()]
            for line in graph_path.read_text().splitlines()[:4]
        ]
        if len(rows) != 4 or any(len(row) < first_column + 4 for row in rows):
            raise ValueError(f"Base graph does not contain the requested submatrix: {graph_path}")

        submatrix = [row[first_column : first_column + 4] for row in rows]
        cell_width = max(
            2,
            1 + max(len(str(value)) for row in submatrix for value in row if value >= 0),
        )

        print(f"{graph_path.name} (rows 0-3, columns {first_column}-{first_column + 3})")
        for row in submatrix:
            cells = [
                ("-1" if value == -1 else f" {value}").ljust(cell_width)
                for value in row
            ]
            print(" ".join(cells).rstrip())


if __name__ == "__main__":
    main()
