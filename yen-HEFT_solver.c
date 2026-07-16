/********************************************************************

    文件名称:
        yen_heft_scheduler.c


    项目:

        基于Yen算法和改进HEFT算法的DAG云任务调度系统


    功能:

        1. 读取有向无环图(DAG)

        2. 使用Yen算法寻找K条候选关键路径

        3. 将每一条候选路径作为假设主路径

        4. 使用改进HEFT算法调度剩余任务

        5. 根据时间和成本综合评价

        6. 输出最优调度方案



    模型说明:

        DAG节点:

            表示任务


        节点权重:

            任务执行时间



        边权重:

            不同虚拟机之间任务切换时间


        特别说明:

            如果两个相邻任务位于同一个虚拟机:

                通信时间 = 0


            如果位于不同虚拟机:

                通信时间 = 原始边权



        虚拟机:

            只考虑一种阿里云单核虚拟机

            所有VM性能相同


        优化目标:

            时间优先，成本次之


        Score:

            Score =
                alpha * Makespan
                +
                beta  * Cost


            默认:

                alpha = 0.8

                beta  = 0.2



********************************************************************/


#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<math.h>




/********************************************************************

                        参数定义区域

********************************************************************/


//最大任务数量
#define MAX_NODE 200


//最大路径长度
#define MAX_PATH 200


//最大虚拟机数量
#define MAX_VM 100


//最大候选路径数量
#define MAX_K 20



//时间权重

#define ALPHA 0.8


//成本权重

#define BETA 0.2



//单位虚拟机价格

//这里抽象化处理

//真实实验时可以替换成阿里云实际价格

#define VM_PRICE 1.0




/********************************************************************

                        DAG图结构


********************************************************************/


typedef struct
{


    /*
        节点数量

        例如:

            A B C D

        node_num=4

    */

    int node_num;




    /*
        边数量

    */

    int edge_num;





    /*
        task_time[i]

        表示第i个任务执行时间


        例如:

            task_time[0]=5


        表示任务A执行5秒

    */

    int task_time[MAX_NODE];





    /*
        edge_time[i][j]


        表示:

            i任务执行完成后

            转移到j任务

            所需要的调度时间



        注意:

            这个值只有在不同VM时生效

    */

    int edge_time[MAX_NODE][MAX_NODE];





    /*
        邻接矩阵


        判断:

            i是否可以到j

    */

    int edge[MAX_NODE][MAX_NODE];



}Graph;



//全局DAG

Graph graph;





/********************************************************************

                        路径结构


********************************************************************/


typedef struct
{


    /*
        保存路径节点


        例如:

            A-B-D-F


        实际保存:

            0 1 3 5

    */

    int node[MAX_PATH];




    /*
        路径长度


        表示包含多少个节点

    */

    int length;





    /*
        Yen算法计算出来的路径权重


        表示:

            理论最长路径长度


        注意:

            这里不是最终成本

    */

    int cost;



}Path;





/********************************************************************

                        VM结构


********************************************************************/


typedef struct
{


    /*
        虚拟机编号

    */

    int id;




    /*
        当前VM最后一个任务结束时间


        新任务必须:

            start >= available


    */

    int available;




    /*
        该VM执行任务数量

    */

    int task_count;




    /*
        保存该VM上的任务

    */

    int tasks[MAX_NODE];



}VirtualMachine;

VirtualMachine machines[MAX_VM];




/********************************************************************

                        调度结果结构


********************************************************************/


typedef struct
{


    /*
        任务编号

    */

    int task;



    /*
        使用哪台VM

    */

    int vm;




    /*
        开始时间

    */

    int start;




    /*
        结束时间

    */

    int finish;



}Schedule;







/********************************************************************

                一条候选路径的HEFT评价结果


********************************************************************/


typedef struct
{


    /*
        使用虚拟机数量

    */

    int vm_number;




    /*
        所有任务完成时间

        即makespan

    */

    int makespan;




    /*
        总成本

    */

    double cost;




    /*
        综合评分


        Score越小越好


    */

    double score;




    /*
        每个任务最终调度结果

    */

    Schedule schedule[MAX_NODE];



}Evaluation;






/********************************************************************

                        工具函数


********************************************************************/


/*
    将字符节点转换为编号


    输入:

        A

    返回:

        0



    方便输入文件使用字母表示节点


*/

int char_to_id(char c)
{

    return c-'A';

}





/*
    将节点编号转换为字符输出


    例如:

        0

    输出:

        A

*/


char id_to_char(int id)
{

    return 'A'+id;

}







/********************************************************************

                    DAG输入函数


********************************************************************/


/*
    输入格式:


    第一行:

        节点数量


    第二行:

        每个节点执行时间


    后续:

        起点 终点 通信时间


    例如:


    6

    5 3 4 7 2 3


    A B 2

    A C 3

    B D 4



********************************************************************/


void read_graph()
{

    int n;


    printf("请输入任务数量:\n");

    scanf("%d",&n);


    graph.node_num=n;



    printf("请输入每个任务执行时间:\n");


    for(int i=0;i<n;i++)
    {

        scanf("%d",
              &graph.task_time[i]);

    }





    printf("请输入边数量:\n");


    scanf("%d",
          &graph.edge_num);





    printf("请输入边信息:\n");


    for(int i=0;i<graph.edge_num;i++)
    {


        char a,b;

        int w;



        scanf(" %c %c %d",
              &a,
              &b,
              &w);



        int x=char_to_id(a);

        int y=char_to_id(b);



        graph.edge[x][y]=1;


        graph.edge_time[x][y]=w;


    }


}






/********************************************************************

                    拓扑排序


********************************************************************/


/*
    使用Kahn算法


    作用:

        DAG合法排序


    后续:

        Yen最长路径DP

        HEFT rank计算

        都需要拓扑序


********************************************************************/


int topo[MAX_NODE];


int topo_sort()
{


    int indegree[MAX_NODE]={0};



    for(int i=0;i<graph.node_num;i++)
    {

        for(int j=0;j<graph.node_num;j++)
        {


            if(graph.edge[i][j])
            {

                indegree[j]++;

            }

        }

    }



    int queue[MAX_NODE];

    int front=0;

    int rear=0;



    for(int i=0;i<graph.node_num;i++)
    {

        if(indegree[i]==0)
        {

            queue[rear++]=i;

        }

    }





    int count=0;



    while(front<rear)
    {


        int u=queue[front++];


        topo[count++]=u;



        for(int v=0;v<graph.node_num;v++)
        {


            if(graph.edge[u][v])
            {


                indegree[v]--;


                if(indegree[v]==0)
                {

                    queue[rear++]=v;

                }

            }

        }


    }




    return count;

}
/********************************************************************

                    第二部分

        DAG环境下 Yen K条最长路径算法


    修正版功能:

        1. 固定源点

        2. 固定汇点

        3. 生成完整源点到汇点路径

        4. 删除重复路径

        5. 支持K条候选关键路径



********************************************************************/



/********************************************************************

                    路径工具函数

********************************************************************/



int same_path(Path *a,Path *b)
{


    if(a->length!=b->length)
        return 0;



    for(int i=0;i<a->length;i++)
    {


        if(a->node[i]!=b->node[i])
            return 0;


    }


    return 1;

}





void copy_path(Path *a,Path *b)
{


    b->length=a->length;


    b->cost=a->cost;



    for(int i=0;i<a->length;i++)
    {

        b->node[i]=a->node[i];

    }


}






void print_path(Path *p)
{


    for(int i=0;i<p->length;i++)
    {


        printf("%c",
        id_to_char(p->node[i]));



        if(i!=p->length-1)
            printf("->");


    }


}








/********************************************************************

                找源点和汇点


********************************************************************/



int source_node;


int sink_node;





/*
    找入度为0节点


*/

int find_source()
{


    for(int i=0;i<graph.node_num;i++)
    {


        int indegree=0;



        for(int j=0;j<graph.node_num;j++)
        {


            if(graph.edge[j][i])
            {

                indegree++;

            }

        }




        if(indegree==0)
            return i;


    }


    return -1;

}






/*
    找出度为0节点


*/

int find_sink()
{


    for(int i=0;i<graph.node_num;i++)
    {


        int outdegree=0;



        for(int j=0;j<graph.node_num;j++)
        {


            if(graph.edge[i][j])
            {

                outdegree++;

            }

        }





        if(outdegree==0)
            return i;


    }



    return -1;

}









/********************************************************************

                临时图


********************************************************************/


Graph temp_graph;





void copy_graph()
{

    temp_graph=graph;

}









/********************************************************************

                固定终点最长路径搜索


    start:

        当前spur节点



    end:

        固定汇点



********************************************************************/


int yen_dist[MAX_NODE];


int yen_pre[MAX_NODE];






Path longest_path_from(
        int start,
        int end)
{


    Path result;



    result.length=0;


    result.cost=-999999;





    for(int i=0;i<MAX_NODE;i++)
    {


        yen_dist[i]=-999999;


        yen_pre[i]=-1;


    }






    yen_dist[start]
        =
        graph.task_time[start];








    /*
        DAG动态规划

    */


    for(int k=0;
        k<graph.node_num;
        k++)
    {



        int u=
            topo[k];



        if(yen_dist[u]<0)
            continue;






        for(int v=0;
            v<graph.node_num;
            v++)
        {


            if(temp_graph.edge[u][v])
            {


                int value;


                value=
                yen_dist[u]

                +

                temp_graph.edge_time[u][v]

                +

                graph.task_time[v];





                if(value>yen_dist[v])
                {

                    yen_dist[v]=value;


                    yen_pre[v]=u;


                }



            }


        }



    }






    /*
        如果终点不可达

    */


    if(yen_dist[end]<0)
    {

        return result;

    }






    result.cost=
        yen_dist[end];





    /*
        根据前驱恢复路径


    */


    int reverse[MAX_PATH];


    int count=0;



    int cur=end;



    while(cur!=-1)
    {


        reverse[count++]=cur;


        cur=yen_pre[cur];


    }






    for(int i=0;
        i<count;
        i++)
    {


        result.node[i]
            =
            reverse[count-i-1];

    }



    result.length=count;




    return result;


}









/********************************************************************

                root路径生成


********************************************************************/


Path get_root(
        Path *p,
        int index)
{


    Path root;


    root.length=0;


    root.cost=0;




    for(int i=0;
        i<=index;
        i++)
    {


        root.node[root.length++]
            =
            p->node[i];


    }



    return root;

}








/********************************************************************

                root + spur 合并


********************************************************************/



Path combine_path(
        Path *root,
        Path *spur)
{


    Path result;


    result.length=0;



    for(int i=0;
        i<root->length-1;
        i++)
    {


        result.node[result.length++]
            =
            root->node[i];


    }




    for(int i=0;
        i<spur->length;
        i++)
    {


        result.node[result.length++]
            =
            spur->node[i];


    }





    result.cost=
        spur->cost;




    return result;


}








/********************************************************************

                判断候选是否重复


********************************************************************/


int path_exist(
        Path *p,
        Path list[],
        int count)
{


    for(int i=0;i<count;i++)
    {


        if(same_path(
            p,
            &list[i]))
        {

            return 1;

        }


    }


    return 0;


}








/********************************************************************

                    Yen算法主体


********************************************************************/


int yen_algorithm(
        int K,
        Path output[])
{


    Path A[MAX_K];


    int A_count=0;




    Path B[MAX_K*MAX_K];


    int B_count=0;






    /*
        初始化源点和汇点


    */


    source_node=
        find_source();



    sink_node=
        find_sink();







    /*
        第一条最长路径


    */


    copy_graph();



    Path first=
        longest_path_from(
            source_node,
            sink_node);






    if(first.length==0)
    {

        return 0;

    }





    A[A_count++]=first;










    while(A_count<K)
    {



        Path current=
            A[A_count-1];








        /*
            遍历偏离点


        */


        for(int i=0;
            i<current.length-1;
            i++)
        {



            Path root=
                get_root(
                    &current,
                    i);





            copy_graph();






            /*
                删除已有路径冲突边


            */


            for(int r=0;
                r<A_count;
                r++)
            {


                int same=1;




                if(A[r].length<=i)
                    continue;






                for(int j=0;
                    j<=i;
                    j++)
                {


                    if(A[r].node[j]
                       !=
                       root.node[j])
                    {


                        same=0;


                        break;

                    }


                }







                if(same)
                {


                    int u=
                    A[r].node[i];


                    int v=
                    A[r].node[i+1];



                    temp_graph.edge[u][v]=0;


                }



            }







            /*
                计算spur


            */


            Path spur=
                longest_path_from(
                    current.node[i],
                    sink_node);







            /*
                不可达

            */


            if(spur.length==0)
                continue;







            Path total=
                combine_path(
                    &root,
                    &spur);








            /*
                必须到达sink


            */


            if(total.node[
                total.length-1]
                !=
                sink_node)
            {

                continue;

            }








            if(!path_exist(
                &total,
                A,
                A_count)

            &&

            !path_exist(
                &total,
                B,
                B_count))
            {


                B[B_count++]=total;


            }




        }






        if(B_count==0)
            break;







        /*
            选择最大候选


        */


        int best=0;



        for(int i=1;
            i<B_count;
            i++)
        {


            if(B[i].cost
                >
                B[best].cost)
            {


                best=i;


            }


        }






        A[A_count++]
            =
            B[best];








        for(int i=best;
            i<B_count-1;
            i++)
        {


            B[i]=B[i+1];


        }



        B_count--;



    }






    for(int i=0;
        i<A_count;
        i++)
    {

        output[i]=A[i];

    }




    return A_count;


}



/********************************************************************

                    第二部分结束


********************************************************************/
/********************************************************************

                    第三部分

              Cost-aware HEFT调度算法


    功能：

    1. Yen生成候选路径后，固定一条主路径

    2. 主路径任务固定VM0

    3. 其他任务使用HEFT调度

    4. 考虑虚拟机间通信时间

    5. 同VM通信时间为0



********************************************************************/



/********************************************************************

                HEFT全局变量


********************************************************************/


// 标记主路径任务
// 1表示属于Yen选择的主路径

int main_path_flag[MAX_NODE];



// HEFT优先级

double rank_u[MAX_NODE];





/********************************************************************

                初始化主路径


输入:

    Yen产生的一条路径


作用:

    将路径上的节点锁定到VM0



********************************************************************/


void set_main_path(Path *path)
{


    int i;



    // 初始化

    for(i=0;i<graph.node_num;i++)
    {

        main_path_flag[i]=0;

    }



    // 标记路径节点

    for(i=0;i<path->length;i++)
    {

        main_path_flag[
            path->node[i]
        ]=1;


    }


}









/********************************************************************

                HEFT rank计算


公式：


rank(i)=

任务执行时间

+

max(

通信时间

+

后继rank

)



********************************************************************/


void calculate_rank()
{


    int i,k;



    // 初始化

    for(i=0;i<graph.node_num;i++)
    {

        rank_u[i]=0;

    }





    // 逆拓扑计算


    for(k=graph.node_num-1;k>=0;k--)
    {


        int u=topo[k];



        double max_value=0;



        for(i=0;i<graph.node_num;i++)
        {



            // 如果u有后继

            if(graph.edge[u][i])
            {



                double value;



                value=

                graph.edge_time[u][i]

                +

                rank_u[i];





                if(value>max_value)

                    max_value=value;



            }


        }





        rank_u[u]

        =

        graph.task_time[u]

        +

        max_value;



    }


}









/********************************************************************

                根据rank排序


rank大的任务优先调度



********************************************************************/


void sort_rank(int order[])
{


    int i,j;



    for(i=0;i<graph.node_num;i++)
    {

        order[i]=i;


    }






    // 冒泡排序


    for(i=0;i<graph.node_num-1;i++)
    {


        for(j=0;j<graph.node_num-i-1;j++)
        {


            if(rank_u[
                order[j]
            ]

            <

            rank_u[
                order[j+1]
            ])
            {



                int temp;



                temp=order[j];



                order[j]=order[j+1];



                order[j+1]=temp;



            }



        }



    }



}









/********************************************************************

                计算任务开始时间


规则：


如果：

父任务和当前任务

在同一VM


通信时间=0



否则：

通信时间=边权


********************************************************************/


int calculate_start(
        int task,
        int vm,
        Evaluation *result)
{


    int start;



    // 当前VM空闲时间

    start=
    machines[vm].available;





    int i;



    // 遍历所有前驱


    for(i=0;i<graph.node_num;i++)
    {


        if(graph.edge[i][task])
        {



            int parent_finish;


            int parent_vm;




            parent_finish=

            result->schedule[i].finish;



            parent_vm=

            result->schedule[i].vm;





            int communication;




            // 同一台VM

            if(parent_vm==vm)
            {


                communication=0;


            }

            else
            {


                communication=

                graph.edge_time[i][task];


            }







            if(parent_finish+
               communication
               >
               start)
            {


                start=

                parent_finish
                +
                communication;



            }



        }



    }





    return start;


}
/********************************************************************

                第三部分B


                HEFT任务调度核心


********************************************************************/







/********************************************************************

                初始化虚拟机


********************************************************************/


void init_vm()
{


    int i;


    for(i=0;i<MAX_VM;i++)
    {


        machines[i].id=i;


        machines[i].available=0;


        machines[i].task_count=0;



    }


}









/********************************************************************

                添加任务到VM


********************************************************************/


void add_task_vm(
        int vm,
        int task)
{


    machines[vm]
    .tasks[
    machines[vm].task_count
    ]

    =
    task;



    machines[vm].task_count++;



}









/********************************************************************

            评价任务放入某个VM后的结果



返回：

综合Score



********************************************************************/


double evaluate_vm(
        int task,
        int vm,
        Evaluation *result,
        int *start,
        int *finish)
{


    /*
        计算开始时间

    */


    *start=

    calculate_start(
        task,
        vm,
        result);





    /*
        完成时间

    */


    *finish=

    *start

    +

    graph.task_time[task];






    /*
        时间因素

    */


    double time_cost;



    time_cost=*finish;







    /*
        VM成本因素


        如果是新VM

        增加成本



    */


    double vm_cost=0;



    if(vm>=result->vm_number)
    {


        vm_cost=

        (*finish)

        *

        VM_PRICE;


    }





    /*
        综合评价


        时间权重大


    */


    return

    0.8*time_cost

    +

    0.2*vm_cost;



}









/********************************************************************

                调度一个任务


********************************************************************/


void schedule_task(
        int task,
        Evaluation *result)
{


    int best_vm=-1;


    int best_start=0;


    int best_finish=0;



    double best_score=99999999;






    /*
        如果属于主路径


        固定VM0


    */


    if(main_path_flag[task])
    {


        best_vm=0;



        best_start=

        calculate_start(
            task,
            0,
            result);



        best_finish=

        best_start

        +

        graph.task_time[task];



    }



    else
    {


        /*
            1.

            尝试已有VM


        */


        int i;



        for(i=0;i<result->vm_number;i++)
        {


            int s,f;



            double score;



            score=

            evaluate_vm(
                task,
                i,
                result,
                &s,
                &f);





            if(score<best_score)
            {


                best_score=score;


                best_vm=i;


                best_start=s;


                best_finish=f;



            }


        }






        /*
            2.

            尝试新建VM


        */


        if(result->vm_number
            <
            MAX_VM)
        {


            int new_vm;


            new_vm=

            result->vm_number;



            int s,f;



            double score;



            score=

            evaluate_vm(
                task,
                new_vm,
                result,
                &s,
                &f);






            if(score<best_score)
            {



                best_vm=new_vm;



                best_start=s;



                best_finish=f;



                result->vm_number++;



            }



        }





    }









    /*
        保存任务结果


    */


    result->schedule[task].vm=

    best_vm;



    result->schedule[task].start=

    best_start;



    result->schedule[task].finish=

    best_finish;








    /*
        更新VM状态


    */


    machines[best_vm].available=

    best_finish;



    add_task_vm(
        best_vm,
        task);



}









/********************************************************************

                HEFT主调度函数



输入:

    Yen产生的一条候选路径



输出:

    Evaluation


********************************************************************/


Evaluation heft_schedule(
        Path *path)
{


    Evaluation result;




    /*
        初始化


    */


    result.vm_number=1;


    result.makespan=0;


    result.cost=0;


    result.score=0;







    init_vm();





    /*
        设置主路径


    */


    set_main_path(path);





    /*
        计算rank


    */


    calculate_rank();






    /*
        rank排序


    */


    int order[MAX_NODE];



    sort_rank(order);








    /*
        按顺序调度


    */


    int i;



    for(i=0;i<graph.node_num;i++)
    {


        schedule_task(
            order[i],
            &result);



    }







    /*
        计算总完成时间


    */


    for(i=0;i<result.vm_number;i++)
    {


        if(
        machines[i].available
        >
        result.makespan)
        {


            result.makespan=

            machines[i].available;


        }



    }






    /*
        成本


    */


    result.cost=

    result.vm_number

    *

    result.makespan

    *

    VM_PRICE;







    /*
        综合评价


    */


    result.score=

    0.8*

    result.makespan

    +

    0.2*

    result.cost;





    return result;



}


/********************************************************************

                    第四部分

                    成本计算与最终输出


    功能:


        1. 根据HEFT调度结果计算成本


        2. 计算综合评分


        3. 比较所有候选关键路径


        4. 输出最终调度方案



********************************************************************/







/********************************************************************

                    成本计算函数


********************************************************************/


/*

    云计算成本模型:



        Cost
        =
        VM数量
        ×
        使用时间
        ×
        单位价格



    因为:

        本实验只考虑一种虚拟机



    所以:

        不需要考虑不同机器价格。



*/


double calculate_cost(Evaluation *result)
{


    /*
        每台VM最大结束时间

    */


    int vm_finish[MAX_VM]={0};





    for(int i=0;
        i<graph.node_num;
        i++)
    {


        int vm=
            result->schedule[i].vm;



        if(vm>=0)
        {



            if(result->schedule[i].finish
                >
                vm_finish[vm])
            {

                vm_finish[vm]
                =
                result->schedule[i].finish;

            }


        }


    }





    double total_time=0;



    for(int i=0;
        i<result->vm_number;
        i++)
    {


        total_time
            +=
            vm_finish[i];

    }






    return total_time*VM_PRICE;


}









/********************************************************************

                    完成评价计算


********************************************************************/


/*

    HEFT调度结束后:


        计算:


            cost


            score



*/


void finish_evaluation(Evaluation *result)
{


    /*
        计算成本

    */

    result->cost=
        calculate_cost(result);




    /*
        综合评价公式:



            Score

            =

            0.8 * 时间

            +

            0.2 * 成本



    */


    result->score=
        ALPHA*
        result->makespan

        +

        BETA*
        result->cost;



}









/********************************************************************

                    打印调度结果


********************************************************************/


void print_schedule(Evaluation *result)
{


    printf("\n\n");

    printf("=================================================\n");


    printf("                 最优调度方案                    \n");


    printf("=================================================\n\n");




    printf("虚拟机数量:");

    printf("%d\n\n",
           result->vm_number);





    printf("-----------------------------------------\n");


    printf("任务执行顺序:\n\n");





    for(int i=0;
        i<graph.node_num;
        i++)
    {


        printf(
        "任务 %c   VM%d   时间:%d --> %d\n",
        id_to_char(i),
        result->schedule[i].vm,
        result->schedule[i].start,
        result->schedule[i].finish);



    }




    printf("-----------------------------------------\n");



    printf("\n总完成时间(Makespan): %d\n",
           result->makespan);



    printf("资源成本(Cost): %.2lf\n",
           result->cost);



    printf("综合评分(Score): %.2lf\n",
           result->score);



    printf("\n=================================================\n");


}










/********************************************************************

                    打印所有候选路径结果


********************************************************************/


void print_all_result(
        Path paths[],
        Evaluation results[],
        int count)
{


    printf("\n\n");

    printf("===============候选路径评价================\n");



    for(int i=0;
        i<count;
        i++)
    {


        printf("\n路径%d:\n",
               i+1);



        print_path(&paths[i]);



        printf("\n");



        printf("VM数量:%d\n",
               results[i].vm_number);



        printf("完成时间:%d\n",
               results[i].makespan);



        printf("成本:%.2lf\n",
               results[i].cost);



        printf("Score:%.2lf\n",
               results[i].score);



    }



    printf("\n============================================\n");

}









/********************************************************************

                    主函数


********************************************************************/


int main()
{


    printf("\n");

    printf("=============================================\n");

    printf(" DAG云任务调度优化系统\n");

    printf(" Yen + Improved HEFT\n");

    printf("=============================================\n");





    /*
        第一步:

            输入DAG

    */


    read_graph();





    /*
        第二步:

            DAG拓扑排序


    */


    int topo_count;


    topo_count=
        topo_sort();




    if(topo_count
       !=
       graph.node_num)
    {


        printf(
        "错误: 输入图不是DAG!\n");


        return 0;

    }








    /*
        第三步:

            Yen生成候选路径


    */



    Path paths[MAX_K];



    int path_count;



    path_count=
        yen_algorithm(
            MAX_K,
            paths);






    printf("\nYen生成%d条候选路径:\n",
           path_count);



    for(int i=0;i<path_count;i++)
    {


        printf("\nP%d:",
               i+1);



        print_path(
            &paths[i]);


        printf("\n");


    }







    /*
        第四步:

            对每条候选路径运行HEFT


    */



    Evaluation evaluations[MAX_K];





    for(int i=0;
        i<path_count;
        i++)
    {



        printf("\n正在优化路径%d...\n",
               i+1);





        /*
            HEFT调度


        */

        evaluations[i]
            =
            heft_schedule(
                &paths[i]);




        /*
            完成成本评价


        */


        finish_evaluation(
            &evaluations[i]);



    }






    /*
        第五步:

            输出所有方案

    */


    print_all_result(
        paths,
        evaluations,
        path_count);







    /*
        第六步:

            寻找最优方案



        Score越小越优



    */


    int best=0;



    for(int i=1;
        i<path_count;
        i++)
    {


        if(
        evaluations[i].score
        <
        evaluations[best].score
        )
        {


            best=i;


        }


    }








    printf("\n\n");

    printf("**********************\n");

    printf("最终选择路径:\n");


    print_path(
        &paths[best]);



    printf("\n");


    printf("**********************\n");







    /*
        输出最终调度

    */


    print_schedule(
        &evaluations[best]);





    return 0;

}
