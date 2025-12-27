#define MAX_RB_NODES 100 //레드블랙트리 최대 노드 수

struct rb_node {
  uint key; //키 값
  uint addr; //디스크 블록 주소
  uint access_time; //최근 접근 시간
  char color; //red = 0, black = 1
  struct rb_node *parent;
  struct rb_node *left;
  struct rb_node *right;
};

struct rb_tree {
  struct rb_node *root;
  struct rb_node nodes[MAX_RB_NODES]; //노트 최대 개수만큼
  uint node_count; //노드 개수
};

void rb_tree_init(struct rb_tree *tree);
struct rb_node* rb_find(struct rb_tree *tree, uint blockno);
void cache_insert(struct rb_tree *tree, uint blockno, uint addr);
void rb_insert(struct rb_tree *tree, struct rb_node *node);
void rb_delete(struct rb_tree *tree, struct rb_node *node);
void print_rb(struct rb_node *node, int depth, int parent_key);
