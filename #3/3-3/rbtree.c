#include "types.h"
#include "defs.h"
#include "rbtree.h"
#include "param.h"

//레드블랙트리 초기화
void
rb_tree_init(struct rb_tree *tree)
{
  tree->root = 0;
  tree->node_count = 0;
}

//키 값에 해당하는 노드 찾아서 리턴 (없으면 0 리턴)
struct rb_node*
rb_find(struct rb_tree *tree, uint key)
{
  //루프부터 리프까지
  struct rb_node *node = tree->root;
  while(node != 0)
  {
    if(key == node->key) //찾았으면
    {
      node->access_time = ticks; //최근 접근 시간 업데이트
      return node;
    }
    else if(key < node->key) node = node->left; //작으면 왼쪽
    else node = node->right; //아니면 오른쪽
  }
  return 0; //없음
}

//재귀적으로 가장 접근 오래된 노드 찾기
void
rb_find_oldest_node(struct rb_node *node, struct rb_node **oldest, uint *oldest_time)
{
  if(node == 0) return; //없으면 리턴

  rb_find_oldest_node(node->left, oldest, oldest_time); //왼쪽 자식 방문
  
  //현재 노드의 접근 시간이 가장 오래되었는지 확인
  if(node->access_time < *oldest_time)
  {
    *oldest_time = node->access_time;
    *oldest = node;
  }
  
  rb_find_oldest_node(node->right, oldest, oldest_time); //오른쪽 자식 방문
}

//레드블랙트리에 추가할 노드 생성 후 rb_insert 호출
void
cache_insert(struct rb_tree *tree, uint key, uint addr)
{
  //이미 가득 차 있다면
  if(tree->node_count >= MAX_RB_NODES)
  {
    //가장 오래된 노드 찾고
    struct rb_node *oldest = 0;
    uint oldest_time = 0xFFFFFFFF;
    rb_find_oldest_node(tree->root, &oldest, &oldest_time);
    if(oldest != 0)
    {
      //노드 삭제, 초기화, count--
      rb_delete(tree, oldest);
      memset(oldest, 0, sizeof(struct rb_node));
      tree->node_count--;
    }
  }
  
  //사용 가능한 노드 위치 찾고 새 노드 추가
  struct rb_node *new_node = 0;
  for(int i = 0; i < MAX_RB_NODES; i++)
  {
    if(tree->nodes[i].key == 0 && tree->nodes[i].addr == 0)
    {
      new_node = &tree->nodes[i];
      break;
    }
  }
  if(new_node == 0) return; //노드 할당 실패

  //노드 초기화 후 값들을 설정
  memset(new_node, 0, sizeof(struct rb_node));
  new_node->key = key;
  new_node->addr = addr;
  new_node->color = 0; //red
  new_node->access_time = ticks;
  
  //해당 노드 삽입 및 count++
  rb_insert(tree, new_node);
  tree->node_count++;
}

//노드를 기준으로 왼쪽으로 회전
void
left_rotate(struct rb_tree *tree, struct rb_node *x)
{
  struct rb_node *y = x->right; //회전할 노드의 우측 자식
  
  //우측 자식의 좌측을 노드의 우측으로
  x->right = y->left;
  if(y->left != 0) y->left->parent = x;
  
  //노드의 우측의 부모를 노드의 부모로
  y->parent = x->parent;
  
  //노드가 루트냐, 좌측 자식이냐, 우측 자식이냐에 따라 조정
  if(x->parent == 0) tree->root = y;
  else if(x == x->parent->left) x->parent->left = y;
  else x->parent->right = y;
  
  //노드의 우측의 좌측을 노드로 하고, 노드의 부모를 노드의 우측으로
  y->left = x;
  x->parent = y;
}

//노드를 기준으로 오른쪽으로 회전
//위의 좌측 회전과 반대로 작동
void
right_rotate(struct rb_tree *tree, struct rb_node *x)
{
  struct rb_node *y = x->left; //회전할 노드의 좌측 자식
  
  //좌측 자식의 우측을 노드의 좌측으로
  x->left = y->right;
  if(y->right != 0) y->right->parent = x;
  
  //노드의 좌측의 부모를 노드의 부모로
  y->parent = x->parent;
  
  //노드가 루트냐, 우측 자식이냐, 좌측 자식이냐에 따라 조정
  if(x->parent == 0) tree->root = y;
  else if(x == x->parent->right) x->parent->right = y;
  else x->parent->left = y;
  
  //노드의 좌측의 우측을 노드로 하고, 노드의 부모를 노드의 좌측으로
  y->right = x;
  x->parent = y;
}

//레드블랙트리 속성 유지를 위해 삽입 후 조정
void
rb_insert_fixup(struct rb_tree *tree, struct rb_node *node)
{
  //현재 보는 노드가 부모가 있고  빨강이면
  while(node->parent != 0 && node->parent->color == 0)
  {
    //부모가 좌측 자식이면
    if(node->parent == node->parent->parent->left)
    {
      struct rb_node *uncle = node->parent->parent->right;
      if(uncle != 0 && uncle->color == 0) //삼촌이 빨강이면
      {
        node->parent->color = uncle->color = 1; //부모와 삼촌은 검정
        node->parent->parent->color = 0; //조부모는 빨강
        node = node->parent->parent; //조부모를 다음에 살펴봄
      }
      else
      {
        if(node == node->parent->right) //노드가 우측 자식이면
        {
          //부모 노드 기준 좌회전
          node = node->parent;
          left_rotate(tree, node);
        }
        //+좌측 자식이면
        node->parent->color = 1; //부모는 검정
        node->parent->parent->color = 0; //조부모는 빨강
        right_rotate(tree, node->parent->parent); //조부모 기준 우회전
      }
    }
    else //부모가 우측 자식
    {
      //처리 방식들은 위와 동일
      struct rb_node *uncle = node->parent->parent->left;
      if(uncle != 0 && uncle->color == 0) //삼촌이 빨강이면
      {
        node->parent->color = uncle->color = 1;
        node->parent->parent->color = 0;
        node = node->parent->parent;
      }
      else
      {
        if(node == node->parent->left) //노드가 좌측 자식이면
        {
          //부모 노드 기준 우회전
          node = node->parent;
          right_rotate(tree, node);
        }
        node->parent->color = 1;
        node->parent->parent->color = 0;
        left_rotate(tree, node->parent->parent); //조부모 기준 좌회전
      }
    }
  }
  tree->root->color = 1; //루트는 검정
}

//레드블랙트리에 새로운 노드를 삽입
void
rb_insert(struct rb_tree *tree, struct rb_node *new_node)
{
  struct rb_node *parent = 0;
  struct rb_node *cur = tree->root;

  //루트에서 내려가며
  while(cur != 0)
  {
    parent = cur;
    if(new_node->key < cur->key) cur = cur->left; //키 값이 작으면 왼쪽
    else cur = cur->right; //아니면 오른쪽
  }
  new_node->parent = parent; //새 노드의 부모 설정
  
  //트리에 삽입
  if(parent == 0) tree->root = new_node;
  else if(new_node->key < parent->key) parent->left = new_node;
  else parent->right = new_node;

  new_node->left = new_node->right = 0; //자식 없음
  new_node->color = 0; //red

  rb_insert_fixup(tree, new_node); //조정
}

//노드  u를 노드 v로 대체함
void
rb_transplant(struct rb_tree *tree, struct rb_node *u, struct rb_node *v)
{
  //u의 위치에 맞게 대체
  if(u->parent == 0) tree->root = v;
  else if(u == u->parent->left) u->parent->left = v;
  else u->parent->right = v;
  
  //부모도 설정
  if(v != 0) v->parent = u->parent;
}

//노드 삭제 후 레드블랙트리 유지를 위해 조정
void
rb_delete_fixup(struct rb_tree *tree, struct rb_node *x)
{
  //x가 루트가 아니고 검정일 동안
  while(x != tree->root && x->color == 1)
  {
    if(x == x->parent->left) //x가 좌측 자식
    {
      struct rb_node *w = x->parent->right; //형제 노드
      if(w->color == 0) //형제가 빨강
      {
        w->color = 1; //형제는 검정
        x->parent->color = 0; //부모는 빨강
        left_rotate(tree, x->parent); //부모 기준 좌회전
        w = x->parent->right; //새로운 형제 노드로 갱신
      }
      //형제 자식들이 검정
      if((w->left == 0 || w->left->color == 1) && (w->right == 0 || w->right->color == 1))
      {
        w->color = 0; //형제는 빨강
        x = x->parent; //x를 자신의 부모로
      }
      else
      {
        //형제 좌측 자식이 빨강 (우측이 검정이니까)
        if(w->right == 0 || w->right->color == 1)
        {
          if(w->left != 0) w->left->color = 1; //형제 좌측 자식 검정
          w->color = 0; //형제는 빨강
          right_rotate(tree, w); //형제 기준 우회전
          w = x->parent->right; //새로운 형제 노드로 갱신
        }
        
        //형제 좌측 자식이 빨강이거나 형제의 우측 자식이 빨강이면
        w->color = x->parent->color; //형제 색 = x의 부모 색
        x->parent->color = 1; //x의 부모는 검정
        if(w->right != 0) w->right->color = 1; //형제 우측 자식 검정
        left_rotate(tree, x->parent); //x의 부모 노드 기준으로 좌회전
        x = tree->root; //x는 루트로
      }
    }
    else //x가 우측 자식 (조건만 반대지 처리 방식 거의 비슷함)
    {
      struct rb_node *w = x->parent->left; //형제 노드
      if(w->color == 0) //형제가 빨강
      {
        w->color = 1;
        x->parent->color = 0;
        right_rotate(tree, x->parent); //부모 기준 우회전
        w = x->parent->left;
      }
      //형제 자식들이 검정
      if((w->right == 0 || w->right->color == 1) && (w->left == 0 || w->left->color == 1))
      {
        w->color = 0;
        x = x->parent;
      }
      else
      {
        //형제 우측 자식이 빨강 (좌측이 검정이니까)
        if(w->left == 0 || w->left->color == 1)
        {
          if(w->right != 0) w->right->color = 1;
          w->color = 0;
          left_rotate(tree, w); //형제 기준 좌회전
          w = x->parent->left;
        }
        
        //형제 좌측 자식이 검정이거나 형제의 좌측 자식이 빨강이면
        w->color = x->parent->color;
        x->parent->color = 1;
        if (w->left != 0) w->left->color = 1; //형제 좌측 자식 검정
        right_rotate(tree, x->parent); //x의 부모 노드 기준으로 우회전
        x = tree->root;
      }
    }
  }
  x->color = 1; //x의 색상을 검정으로
}

//레드블랙트리에서 노드 삭제
void
rb_delete(struct rb_tree *tree, struct rb_node *del) //트리, 지울 노드
{
  struct rb_node *x; //재조정에 사용할 노드
  struct rb_node *y = del; //삭제할 노드 저장
  int original_color = y->color; //삭제할 노드의 본래 색

  if(del->left == 0) //삭제할 노드에 좌측 자식 없음
  {
    x = del->right; //del의 우측 자식으로 설정
    rb_transplant(tree, del, del->right); //del을 del의 우측 자식으로 대체
  }
  else if(del->right == 0)  //좌측은 있는데 우측 자식 없음
  {
    x = del->left; //x를 del의 좌측 자식으로
    rb_transplant(tree, del, del->left); //del을 del의 좌측 자식으로 대체
  }
  else //자식 둘 다 있음
  {
    //우측 서브 트리에서 최소 노드 찾아서 y로
    struct rb_node *minimum = del->right;
    while(minimum->left != 0) minimum = minimum->left;
    y = minimum;
    
    original_color = y->color; //y의 본래 색 저장
    x = y->right; //x를 y의 우측 자식으로
    
    //y의 부모가 del과 같다면
    if(y->parent == del && x != 0) x->parent = y; //x의 부모를  y로
    else //아니라면
    {
      rb_transplant(tree, y, y->right); //y를 y의 우측 자식으로 대체
      y->right = del->right; //y의 우측 자식을 del의 우측 자식으로 하고
      if(y->right != 0) y->right->parent = y; //y의 우측 자식의 부모를 y로 갱신
    }
    
    rb_transplant(tree, del, y); //del을 y로 대체
    y->left = del->left; //y의 좌측 자식을 del의 좌측 자식으로 하고
    if(y->left != 0) y->left->parent = y; //y의 좌측 자식의 부모를 y로 갱신
    y->color = del->color; //y의 색상을 del의 색상으로
  }
  
  //black을 삭제했다면 문제가 생길 수 있기에 조정
  if(original_color == 1 && x != 0) rb_delete_fixup(tree, x);
}

//preorder로 살펴보며 레드블랙트리의 노드들 출력
void print_rb(struct rb_node *node, int depth, int parent_key)
{
  if(node == 0) return; //노드 없으면 리턴
   
  if(node->color == 0) //현재 노드 출력
    cprintf("key: %d, val: %d, depth: %d, color: R, parent key: %d\n",
            node->key, node->addr, depth, parent_key);
  else
    cprintf("key: %d, val: %d, depth: %d, color: B, parent key: %d\n",
            node->key, node->addr, depth, parent_key);

  //재귀적으로 좌측 이후 우측 살핌
  print_rb(node->left, depth + 1, node->key);
  print_rb(node->right, depth + 1, node->key);
}

